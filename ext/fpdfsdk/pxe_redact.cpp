// 실제 가림(설계 6.5). 쪽 내용에서 사각형과 겹치는 글자 · 그림 화소를 지운다.
// 덮는 상자만 그리는 "보이는 가림"과 달리 글자 추출 · 복사로도 되살릴 수 없게 한다.
#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "core/fpdfapi/edit/cpdf_pagecontentgenerator.h"
#include "core/fpdfapi/font/cpdf_font.h"
#include "core/fpdfapi/page/cpdf_form.h"
#include "core/fpdfapi/page/cpdf_formobject.h"
#include "core/fpdfapi/page/cpdf_image.h"
#include "core/fpdfapi/page/cpdf_imageobject.h"
#include "core/fpdfapi/page/cpdf_page.h"
#include "core/fpdfapi/page/cpdf_pageobject.h"
#include "core/fpdfapi/page/cpdf_textobject.h"
#include "core/fxcrt/compiler_specific.h"
#include "core/fxcrt/fx_coordinates.h"
#include "core/fxge/dib/cfx_dibitmap.h"
#include "fpdfsdk/cpdfsdk_helpers.h"
#include "public/pxe_ext.h"

namespace {

bool Overlaps(const CFX_FloatRect& a, const CFX_FloatRect& b) {
  return a.left < b.right && b.left < a.right && a.bottom < b.top &&
         b.bottom < a.top;
}

bool HitsAny(const std::vector<CFX_FloatRect>& rects, const CFX_FloatRect& r) {
  for (const auto& x : rects) {
    if (Overlaps(x, r)) {
      return true;
    }
  }
  return false;
}

bool IsVertical(const CPDF_TextObject* text) {
  RetainPtr<CPDF_Font> font = text->GetFont();
  return font && font->IsVertWriting();
}

// 폼 XObject 안(중첩 포함)에 글자 객체가 있는지
bool FormHasText(const CPDF_FormObject* form_obj, int depth) {
  if (depth > 16) {
    return true;  // 너무 깊으면 안전하게 "있다"로 본다
  }
  const CPDF_Form* form = form_obj->form();
  for (size_t i = 0; i < form->GetPageObjectCount(); ++i) {
    const CPDF_PageObject* obj = form->GetPageObjectByIndex(i);
    if (!obj) {
      continue;
    }
    if (obj->IsText()) {
      return true;
    }
    if (obj->IsForm() && FormHasText(obj->AsForm(), depth + 1)) {
      return true;
    }
  }
  return false;
}

// 글자 객체 하나를 처리한다. 지운 글자 수를 돌려주고, 남길 조각을 replacements 에 담는다.
// 조각이 비어 있고 돌려준 값이 0 보다 크면 객체 전체를 지운다.
int RedactText(CPDF_TextObject* text,
               const std::vector<CFX_FloatRect>& rects,
               std::vector<std::unique_ptr<CPDF_TextObject>>* replacements) {
  const size_t n = text->CharCount();
  if (n == 0) {
    return 0;
  }
  const CFX_Matrix matrix = text->GetTextMatrix();
  const CFX_FloatRect box = text->GetOriginalRect();
  const bool vertical = IsVertical(text);
  std::vector<bool> kill(n, false);
  int killed = 0;
  for (size_t i = 0; i < n; ++i) {
    const CPDF_TextObject::Item item = text->GetCharInfo(i);
    const float width = std::max(text->GetCharWidth(item.char_code_), 0.01f);
    CFX_FloatRect glyph =
        vertical ? CFX_FloatRect(box.left, item.origin_.y - width, box.right,
                                 item.origin_.y)
                 : CFX_FloatRect(item.origin_.x, box.bottom,
                                 item.origin_.x + width, box.top);
    if (HitsAny(rects, matrix.TransformRect(glyph))) {
      kill[i] = true;
      ++killed;
    }
  }
  if (killed == 0 || vertical || static_cast<size_t>(killed) == n) {
    return vertical && killed ? static_cast<int>(n) : killed;
  }
  // 남는 글자를 연속 구간마다 새 글자 객체로 만든다. 구간 안의 글자 간격은 원래 위치를 그대로 쓴다.
  RetainPtr<CPDF_Font> font = text->GetFont();
  const std::vector<uint32_t>& codes = text->GetCharCodes();
  const std::vector<float>& positions = text->GetCharPositions();
  // 최신 PDFium 의 char_positions_[i] 는 i 번째 글자의 시작 위치(글자 공간, 0 번은 0)다.
  auto origin_x = [&](size_t i) { return i < positions.size() ? positions[i] : 0.0f; };
  size_t start = 0;
  while (start < n) {
    if (kill[start]) {
      ++start;
      continue;
    }
    size_t end = start;
    while (end + 1 < n && !kill[end + 1]) {
      ++end;
    }
    ByteString encoded;
    std::vector<float> absolute;
    const float base = origin_x(start);
    for (size_t i = start; i <= end; ++i) {
      font->AppendChar(&encoded, codes[i]);
      if (i > start) {
        absolute.push_back(origin_x(i) - base);
      }
    }
    std::unique_ptr<CPDF_TextObject> piece = text->Clone();
    piece->SetText(encoded);
    if (!absolute.empty()) {
      piece->SetAbsolutePositions(absolute);
    }
    CFX_Matrix moved = matrix;
    const CFX_PointF at = matrix.Transform(CFX_PointF(base, 0));
    moved.e = at.x;
    moved.f = at.y;
    piece->SetTextMatrix(moved);
    piece->SetDirty(true);
    replacements->push_back(std::move(piece));
    start = end + 1;
  }
  return killed;
}

// 그림의 겹친 화소를 칠한다. 칠했으면 true.
bool RedactImage(CPDF_Document* doc,
                 CPDF_ImageObject* image,
                 const std::vector<CFX_FloatRect>& rects,
                 uint32_t fill_rgb,
                 bool* remove) {
  RetainPtr<CFX_DIBitmap> bitmap = image->GetIndependentBitmap();
  if (!bitmap) {
    *remove = true;  // 해석할 수 없는 그림은 통째로 지운다
    return true;
  }
  const FXDIB_Format format = bitmap->GetFormat();
  if (format != FXDIB_Format::kBgr && format != FXDIB_Format::kBgrx &&
      format != FXDIB_Format::kBgra) {
    if (!bitmap->ConvertFormat(FXDIB_Format::kBgr)) {
      *remove = true;
      return true;
    }
  }
  const int width = bitmap->GetWidth();
  const int height = bitmap->GetHeight();
  const int bytes = bitmap->GetBPP() / 8;
  const CFX_Matrix inverse = image->matrix().GetInverse();
  const uint8_t r = (fill_rgb >> 16) & 0xff;
  const uint8_t g = (fill_rgb >> 8) & 0xff;
  const uint8_t b = fill_rgb & 0xff;
  bool painted = false;
  for (const auto& rect : rects) {
    if (!Overlaps(rect, image->GetRect())) {
      continue;
    }
    // 그림 공간은 단위 정사각형(0,0)-(1,1)이고 화소 첫 줄이 위(y=1)다.
    const CFX_FloatRect unit = inverse.TransformRect(rect);
    const int x0 = std::clamp(static_cast<int>(std::floor(unit.left * width)), 0, width);
    const int x1 = std::clamp(static_cast<int>(std::ceil(unit.right * width)), 0, width);
    const int y0 = std::clamp(static_cast<int>(std::floor((1 - unit.top) * height)), 0, height);
    const int y1 = std::clamp(static_cast<int>(std::ceil((1 - unit.bottom) * height)), 0, height);
    for (int y = y0; y < y1; ++y) {
      pdfium::span<uint8_t> line = bitmap->GetWritableScanline(y);
      for (int x = x0; x < x1; ++x) {
        const size_t at = static_cast<size_t>(x) * bytes;
        line[at] = b;
        line[at + 1] = g;
        line[at + 2] = r;
        if (bytes == 4) {
          line[at + 3] = 0xff;
        }
        painted = true;
      }
    }
  }
  if (painted) {
    // 같은 그림을 다른 자리에서도 쓸 수 있으므로 원래 그림을 고치지 않고 새 그림을 붙인다.
    auto fresh = pdfium::MakeRetain<CPDF_Image>(doc);
    fresh->SetImage(bitmap);
    image->SetImage(std::move(fresh));
    image->SetDirty(true);
  }
  return painted;
}

}  // namespace

FPDF_EXPORT int FPDF_CALLCONV PXEPage_Redact(FPDF_PAGE page,
                                            const float* rects,
                                            int count,
                                            unsigned int fill_rgb) {
  CPDF_Page* p = CPDFPageFromFPDFPage(page);
  if (!p || !rects || count <= 0) {
    return -1;
  }
  std::vector<CFX_FloatRect> areas;
  for (int i = 0; i < count; ++i) {
    // SAFETY: 호출하는 쪽이 rects 에 count*4 개의 실수가 있음을 보장한다.
    UNSAFE_BUFFERS(areas.emplace_back(rects[i * 4], rects[i * 4 + 1],
                                      rects[i * 4 + 2], rects[i * 4 + 3]));
    areas.back().Normalize();
  }
  // 1차: 지울 수 없는 것이 있는지 먼저 본다. 있으면 아무것도 바꾸지 않는다(부분 적용 방지).
  for (size_t i = 0; i < p->GetPageObjectCount(); ++i) {
    CPDF_PageObject* obj = p->GetPageObjectByIndex(i);
    if (obj && obj->IsForm() && HitsAny(areas, obj->GetRect()) &&
        FormHasText(obj->AsForm(), 0)) {
      return -1;
    }
  }
  int affected = 0;
  // 뒤에서부터 처리해 삽입 · 삭제로 앞 번호가 밀리지 않게 한다.
  for (size_t idx = p->GetPageObjectCount(); idx > 0; --idx) {
    const size_t i = idx - 1;
    CPDF_PageObject* obj = p->GetPageObjectByIndex(i);
    if (!obj || !HitsAny(areas, obj->GetRect())) {
      continue;
    }
    if (CPDF_TextObject* text = obj->AsText()) {
      std::vector<std::unique_ptr<CPDF_TextObject>> pieces;
      const int killed = RedactText(text, areas, &pieces);
      if (killed == 0) {
        continue;
      }
      affected += killed;
      // 남는 조각은 원래 객체와 같은 내용 스트림에 둔다. 그래야 그 스트림이 통째로 다시 쓰인다.
      const int32_t stream = text->GetContentStream();
      // ErasePageObjectAtIndex 는 스트림을 다시 쓸 대상으로 표시하지 않아 원래 글자가 남는다.
      // RemovePageObject 는 dirty_streams_ 에 넣으므로 GenerateContent 가 그 스트림을 새로 만든다.
      p->RemovePageObject(text);
      size_t at = i;
      for (auto& piece : pieces) {
        piece->SetContentStream(stream);
        p->InsertPageObjectAtIndex(at++, std::move(piece));
      }
    } else if (CPDF_ImageObject* image = obj->AsImage()) {
      bool remove = false;
      if (RedactImage(p->GetDocument(), image, areas, fill_rgb, &remove)) {
        ++affected;
      }
      if (remove) {
        p->RemovePageObject(image);
      }
    }
  }
  CPDF_PageContentGenerator generator(p);
  generator.GenerateContent();
  return affected;
}
