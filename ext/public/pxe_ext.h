// Loworld PDF 엔진 확장 API(PXE_). PDFium 공개 API 에 없는 편집 기능을 더한다.
// 이 헤더는 빌드 때 pdfium/public/ 에 복사된다. 이름이 PXE 로 시작하는 함수만 WASM 에서 내보낸다.
#ifndef PUBLIC_PXE_EXT_H_
#define PUBLIC_PXE_EXT_H_

#include "fpdfview.h"

#ifdef __cplusplus
extern "C" {
#endif

// 확장 API 판. 화면이 기능을 쓰기 전에 확인한다. 함수를 더하거나 뜻을 바꾸면 올린다.
FPDF_EXPORT int FPDF_CALLCONV PXE_GetApiVersion();

// 빌드 정보(JSON, UTF-8): PDFium 리비전, 확장 커밋, Emscripten 판.
FPDF_EXPORT const char* FPDF_CALLCONV PXE_GetBuildInfo();

// 문서 카탈로그의 /Lang 을 정한다(PDF/UA). lang 은 BCP 47(예: "ko-KR").
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetLang(FPDF_DOCUMENT document,
                                                  FPDF_BYTESTRING lang);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // PUBLIC_PXE_EXT_H_
