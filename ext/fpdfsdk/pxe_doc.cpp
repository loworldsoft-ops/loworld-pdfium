// 문서 단위 확장(설계 6.3 "문서" 묶음). PDFium 내부 객체(CPDF_Document)를 직접 다룬다.
// 내부 API 는 PDFium 리비전마다 바뀔 수 있으므로, 깨지면 매주 빌드가 실패해 바로 알 수 있게 한다.
#include "public/pxe_ext.h"

#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_document.h"
#include "core/fpdfapi/parser/cpdf_string.h"
#include "fpdfsdk/cpdfsdk_helpers.h"
#include "fpdfsdk/pxe_build_info.h"

FPDF_EXPORT int FPDF_CALLCONV PXE_GetApiVersion() {
  return 3;
}

FPDF_EXPORT const char* FPDF_CALLCONV PXE_GetBuildInfo() {
  return PXE_BUILD_INFO;
}

FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetLang(FPDF_DOCUMENT document,
                                                  FPDF_BYTESTRING lang) {
  CPDF_Document* doc = CPDFDocumentFromFPDFDocument(document);
  if (!doc || !lang || !lang[0]) {
    return false;
  }
  RetainPtr<CPDF_Dictionary> root = doc->GetMutableRoot();
  if (!root) {
    return false;
  }
  root->SetNewFor<CPDF_String>("Lang", ByteString(lang));
  return true;
}
