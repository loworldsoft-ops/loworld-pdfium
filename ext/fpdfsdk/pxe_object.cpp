// 객체 편집 확장(설계 6.3 "문서" · "양식" 묶음).
// 화면 쪽(엔진 워커)이 PDF 문법 원문으로 사전 · 스트림을 만들고 이어 붙인다. C++ 쪽은 해석과 연결만 한다.
// 그래서 주석 · 쪽 번호 표시 · 목차 · 양식 필드를 새로 더할 때 C++ 를 다시 빌드하지 않아도 된다.
#include <utility>

#include "core/fpdfapi/font/cpdf_font.h"
#include "core/fpdfapi/page/cpdf_page.h"
#include "core/fpdfapi/parser/cpdf_array.h"
#include "core/fpdfapi/parser/cpdf_boolean.h"
#include "core/fpdfapi/parser/cpdf_name.h"
#include "core/fpdfapi/parser/cpdf_string.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_document.h"
#include "core/fpdfapi/parser/cpdf_reference.h"
#include "core/fpdfapi/parser/cpdf_stream.h"
#include "core/fpdfapi/parser/cpdf_syntax_parser.h"
#include "core/fpdfdoc/cpdf_annot.h"
#include "core/fpdfdoc/cpdf_formcontrol.h"
#include "core/fpdfdoc/cpdf_formfield.h"
#include "core/fpdfdoc/cpdf_generateap.h"
#include "core/fpdfdoc/cpdf_interactiveform.h"
#include "core/fxcrt/cfx_read_only_span_stream.h"
#include "core/fxcrt/compiler_specific.h"
#include "core/fxcrt/data_vector.h"
#include "core/fpdfapi/page/cpdf_annotcontext.h"
#include "fpdfsdk/cpdfsdk_helpers.h"
#include "public/pxe_ext.h"

namespace {

RetainPtr<CPDF_Object> ParseSource(CPDF_Document* doc, FPDF_BYTESTRING source) {
  if (!doc || !source || !source[0]) {
    return nullptr;
  }
  // 문법 해석기는 끝에서 다음 낱말을 살피므로 공백을 하나 덧붙인다.
  ByteString text = ByteString(source) + " ";
  auto stream = pdfium::MakeRetain<CFX_ReadOnlySpanStream>(text.unsigned_span());
  CPDF_SyntaxParser parser(std::move(stream));
  return parser.GetObjectBody(doc);
}

RetainPtr<CPDF_Dictionary> MutableDictOf(CPDF_Document* doc, int objnum) {
  if (!doc || objnum <= 0) {
    return nullptr;
  }
  RetainPtr<CPDF_Object> obj =
      doc->GetOrParseIndirectObject(static_cast<uint32_t>(objnum));
  if (!obj) {
    return nullptr;
  }
  if (CPDF_Stream* stream = obj->AsMutableStream()) {
    return stream->GetMutableDict();
  }
  return pdfium::WrapRetain(obj->AsMutableDictionary());
}

bool SetEntry(CPDF_Document* doc,
              RetainPtr<CPDF_Dictionary> dict,
              FPDF_BYTESTRING key,
              FPDF_BYTESTRING value_source) {
  if (!dict || !key || !key[0]) {
    return false;
  }
  if (!value_source) {
    dict->RemoveFor(key);
    return true;
  }
  RetainPtr<CPDF_Object> value = ParseSource(doc, value_source);
  if (!value) {
    return false;
  }
  dict->SetFor(key, std::move(value));
  return true;
}

}  // namespace

FPDF_EXPORT int FPDF_CALLCONV PXEDoc_AddObject(FPDF_DOCUMENT document,
                                              FPDF_BYTESTRING source) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  RetainPtr<CPDF_Object> obj = ParseSource(doc, source);
  if (!obj || obj->IsReference()) {
    return 0;
  }
  return static_cast<int>(doc->AddIndirectObject(std::move(obj)));
}

FPDF_EXPORT int FPDF_CALLCONV PXEDoc_AddStream(FPDF_DOCUMENT document,
                                              FPDF_BYTESTRING dict_source,
                                              const unsigned char* data,
                                              unsigned long size) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  RetainPtr<CPDF_Object> parsed = ParseSource(doc, dict_source);
  if (!parsed || !parsed->IsDictionary() || (!data && size)) {
    return 0;
  }
  RetainPtr<CPDF_Dictionary> dict = pdfium::WrapRetain(parsed->AsMutableDictionary());
  DataVector<uint8_t> bytes;
  if (size) {
    // SAFETY: 호출하는 쪽이 data 에 size 바이트가 있음을 보장한다.
    UNSAFE_BUFFERS(bytes.assign(data, data + size));
  }
  auto stream = pdfium::MakeRetain<CPDF_Stream>(std::move(bytes), std::move(dict));
  return static_cast<int>(doc->AddIndirectObject(std::move(stream)));
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetDictEntry(FPDF_DOCUMENT document,
                                                       int objnum,
                                                       FPDF_BYTESTRING key,
                                                       FPDF_BYTESTRING value_source) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  return SetEntry(doc, MutableDictOf(doc, objnum), key, value_source);
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetCatalogEntry(FPDF_DOCUMENT document,
                                                          FPDF_BYTESTRING key,
                                                          FPDF_BYTESTRING value_source) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  if (!doc) {
    return false;
  }
  return SetEntry(doc, doc->GetMutableRoot(), key, value_source);
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetInfoEntry(FPDF_DOCUMENT document,
                                                       FPDF_BYTESTRING key,
                                                       FPDF_BYTESTRING value_source) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  if (!doc) {
    return false;
  }
  return SetEntry(doc, doc->GetInfo(), key, value_source);
}

FPDF_EXPORT int FPDF_CALLCONV PXEPage_GetObjNum(FPDF_PAGE page) {
  CPDF_Page* p = CPDFPageFromFPDFPage(page);
  if (!p || !p->GetDict()) {
    return 0;
  }
  return static_cast<int>(p->GetDict()->GetObjNum());
}

FPDF_EXPORT int FPDF_CALLCONV PXEFont_GetObjNum(FPDF_FONT font) {
  CPDF_Font* f = CPDFFontFromFPDFFont(font);
  if (!f || !f->GetFontDict()) {
    return 0;
  }
  return static_cast<int>(f->GetFontDict()->GetObjNum());
}

FPDF_EXPORT int FPDF_CALLCONV PXEAnnot_GetObjNum(FPDF_ANNOTATION annot) {
  CPDF_AnnotContext* context = CPDFAnnotContextFromFPDFAnnotation(annot);
  if (!context || !context->GetAnnotDict()) {
    return 0;
  }
  return static_cast<int>(context->GetAnnotDict()->GetObjNum());
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEPage_AddAnnotRef(FPDF_DOCUMENT document,
                                                       FPDF_PAGE page,
                                                       int objnum) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  CPDF_Page* p = CPDFPageFromFPDFPage(page);
  RetainPtr<CPDF_Dictionary> annot = MutableDictOf(doc, objnum);
  if (!doc || !p || !annot) {
    return false;
  }
  RetainPtr<CPDF_Dictionary> page_dict = p->GetMutableDict();
  page_dict->GetOrCreateArrayFor("Annots")->AppendNew<CPDF_Reference>(
      doc, static_cast<uint32_t>(objnum));
  if (page_dict->GetObjNum()) {
    annot->SetNewFor<CPDF_Reference>("P", doc, page_dict->GetObjNum());
  }
  return true;
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEAnnot_GenerateAP(FPDF_DOCUMENT document,
                                                       int objnum) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  RetainPtr<CPDF_Dictionary> dict = MutableDictOf(doc, objnum);
  if (!dict) {
    return false;
  }
  CPDF_Annot::Subtype subtype =
      CPDF_Annot::StringToAnnotSubtype(dict->GetNameFor("Subtype"));
  return CPDF_GenerateAP::GenerateAnnotAP(doc, dict.Get(), subtype);
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEForm_GenerateAP(FPDF_DOCUMENT document,
                                                      int widget_objnum,
                                                      int type) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  RetainPtr<CPDF_Dictionary> dict = MutableDictOf(doc, widget_objnum);
  if (!dict || type < 0 || type > 2) {
    return false;
  }
  CPDF_GenerateAP::GenerateFormAP(doc, dict.Get(),
                                  static_cast<CPDF_GenerateAP::FormType>(type));
  return true;
}

FPDF_EXPORT int FPDF_CALLCONV PXEForm_SetValue(FPDF_DOCUMENT document,
                                              FPDF_BYTESTRING full_name,
                                              FPDF_WIDESTRING value,
                                              FPDF_BOOL checked) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  if (!doc || !full_name) {
    return 0;
  }
  CPDF_InteractiveForm form(doc);
  const WideString name = WideString::FromUTF8(full_name);
  if (form.CountFields(name) == 0) {
    return 0;
  }
  CPDF_FormField* field = form.GetField(0, name);
  if (!field) {
    return 0;
  }
  const WideString text = value ? WideStringFromFPDFWideString(value) : WideString();
  auto regenerate = [&](CPDF_GenerateAP::FormType type) {
    for (int i = 0; i < field->CountControls(); ++i) {
      CPDF_FormControl* control = field->GetControl(i);
      if (!control || !control->GetWidgetDict()) {
        continue;
      }
      RetainPtr<CPDF_Dictionary> widget = MutableDictOf(
          doc, static_cast<int>(control->GetWidgetDict()->GetObjNum()));
      if (widget) {
        CPDF_GenerateAP::GenerateFormAP(doc, widget.Get(), type);
      }
    }
  };
  switch (field->GetType()) {
    case CPDF_FormField::kText:
    case CPDF_FormField::kRichText:
      field->SetValue(text, NotificationOption::kDoNotNotify);
      regenerate(CPDF_GenerateAP::kTextField);
      return 1;
    case CPDF_FormField::kComboBox:
      field->SetValue(text, NotificationOption::kDoNotNotify);
      regenerate(CPDF_GenerateAP::kComboBox);
      return 1;
    case CPDF_FormField::kListBox: {
      field->ClearSelection(NotificationOption::kDoNotNotify);
      const int index = field->FindOption(text);
      if (index >= 0) {
        field->SetItemSelection(index, NotificationOption::kDoNotNotify);
      }
      regenerate(CPDF_GenerateAP::kListBox);
      return 1;
    }
    case CPDF_FormField::kCheckBox:
      for (int i = 0; i < field->CountControls(); ++i) {
        field->CheckControl(i, !!checked, NotificationOption::kDoNotNotify);
      }
      return 1;
    case CPDF_FormField::kRadioButton:
      for (int i = 0; i < field->CountControls(); ++i) {
        CPDF_FormControl* control = field->GetControl(i);
        if (control && control->GetExportValue() == text) {
          field->CheckControl(i, true, NotificationOption::kDoNotNotify);
          return 1;
        }
      }
      return 0;
    default:
      return -1;
  }
}

namespace {

// 표준 14 글꼴 하나를 간접 객체로 만들어 /DR /Font 에 이름으로 둔다(이미 있으면 그대로).
void EnsureStandardFont(CPDF_Document* doc,
                        CPDF_Dictionary* fonts,
                        const char* key,
                        const char* base_font,
                        bool win_ansi) {
  if (fonts->KeyExist(key)) {
    return;
  }
  auto font = doc->NewIndirect<CPDF_Dictionary>();
  font->SetNewFor<CPDF_Name>("Type", "Font");
  font->SetNewFor<CPDF_Name>("Subtype", "Type1");
  font->SetNewFor<CPDF_Name>("BaseFont", base_font);
  if (win_ansi) {
    font->SetNewFor<CPDF_Name>("Encoding", "WinAnsiEncoding");
  }
  fonts->SetNewFor<CPDF_Reference>(key, doc, font->GetObjNum());
}

RetainPtr<CPDF_Dictionary> EnsureAcroForm(CPDF_Document* doc) {
  RetainPtr<CPDF_Dictionary> root = doc->GetMutableRoot();
  if (!root) {
    return nullptr;
  }
  RetainPtr<CPDF_Dictionary> acro = root->GetMutableDictFor("AcroForm");
  if (!acro) {
    acro = doc->NewIndirect<CPDF_Dictionary>();
    root->SetNewFor<CPDF_Reference>("AcroForm", doc, acro->GetObjNum());
  }
  acro->GetOrCreateArrayFor("Fields");
  if (!acro->KeyExist("DA")) {
    acro->SetNewFor<CPDF_String>("DA", "/Helv 0 Tf 0 g");
  }
  RetainPtr<CPDF_Dictionary> dr = acro->GetOrCreateDictFor("DR");
  RetainPtr<CPDF_Dictionary> fonts = dr->GetOrCreateDictFor("Font");
  EnsureStandardFont(doc, fonts.Get(), "Helv", "Helvetica", true);
  EnsureStandardFont(doc, fonts.Get(), "ZaDb", "ZapfDingbats", false);
  return acro;
}

}  // namespace

FPDF_EXPORT int FPDF_CALLCONV PXEForm_AddField(FPDF_DOCUMENT document,
                                              FPDF_PAGE page,
                                              FPDF_BYTESTRING widget_source) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  CPDF_Page* p = CPDFPageFromFPDFPage(page);
  if (!doc || !p) {
    return 0;
  }
  RetainPtr<CPDF_Object> parsed = ParseSource(doc, widget_source);
  RetainPtr<CPDF_Dictionary> widget =
      parsed ? ToDictionary(std::move(parsed)) : nullptr;
  if (!widget || !widget->KeyExist("FT") || !widget->KeyExist("T")) {
    return 0;
  }
  const WideString name = widget->GetUnicodeTextFor("T");
  if (name.IsEmpty()) {
    return 0;
  }
  {
    CPDF_InteractiveForm existing(doc);
    if (existing.CountFields(name) > 0) {
      return -2;
    }
  }
  RetainPtr<CPDF_Dictionary> acro = EnsureAcroForm(doc);
  if (!acro) {
    return 0;
  }
  const ByteString ft = widget->GetNameFor("FT");
  const uint32_t objnum = doc->AddIndirectObject(widget);
  RetainPtr<CPDF_Dictionary> page_dict = p->GetMutableDict();
  page_dict->GetOrCreateArrayFor("Annots")->AppendNew<CPDF_Reference>(doc,
                                                                      objnum);
  if (page_dict->GetObjNum()) {
    widget->SetNewFor<CPDF_Reference>("P", doc, page_dict->GetObjNum());
  }
  acro->GetOrCreateArrayFor("Fields")->AppendNew<CPDF_Reference>(doc, objnum);
  if (ft == "Tx") {
    CPDF_GenerateAP::GenerateFormAP(doc, widget.Get(),
                                    CPDF_GenerateAP::kTextField);
  } else if (ft == "Ch") {
    const bool combo = (widget->GetIntegerFor("Ff") & (1 << 17)) != 0;
    CPDF_GenerateAP::GenerateFormAP(
        doc, widget.Get(),
        combo ? CPDF_GenerateAP::kComboBox : CPDF_GenerateAP::kListBox);
  }
  return static_cast<int>(objnum);
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV
PXEForm_SetNeedAppearances(FPDF_DOCUMENT document, FPDF_BOOL need) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  if (!doc || !doc->GetRoot()) {
    return false;
  }
  RetainPtr<CPDF_Dictionary> acro =
      doc->GetMutableRoot()->GetMutableDictFor("AcroForm");
  if (!acro) {
    return false;
  }
  acro->SetNewFor<CPDF_Boolean>("NeedAppearances", !!need);
  return true;
}
