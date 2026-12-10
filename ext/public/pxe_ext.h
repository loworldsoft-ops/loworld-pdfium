// Loworld PDF 엔진 확장 API(PXE_). PDFium 공개 API 에 없는 편집 기능을 더한다.
// 이 헤더는 빌드 때 pdfium/public/ 에 복사된다. 이름이 PXE 로 시작하는 함수만 WASM 에서 내보낸다.
//
// 객체 원문(source)은 PDF 문법(ISO 32000 7.3) 그대로다. 예: "<< /Type /Annot /Subtype /Line >>".
// 간접 참조("12 0 R")도 쓸 수 있다. 글자는 UTF-16BE 16진 문자열(<FEFF…>)로 넣는다.
#ifndef PUBLIC_PXE_EXT_H_
#define PUBLIC_PXE_EXT_H_

#include "fpdf_annot.h"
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

// ---- 객체 편집(판 2) ----

// 원문을 해석해 간접 객체로 더하고 객체 번호를 돌려준다. 실패하면 0.
FPDF_EXPORT int FPDF_CALLCONV PXEDoc_AddObject(FPDF_DOCUMENT document,
                                              FPDF_BYTESTRING source);

// 사전 원문과 바이트로 스트림을 만들어 간접 객체로 더한다. /Length 는 자동. 실패하면 0.
FPDF_EXPORT int FPDF_CALLCONV PXEDoc_AddStream(FPDF_DOCUMENT document,
                                              FPDF_BYTESTRING dict_source,
                                              const unsigned char* data,
                                              unsigned long size);

// 간접 객체(사전 또는 스트림의 사전)의 항목을 정한다. value_source 가 NULL 이면 항목을 지운다.
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetDictEntry(FPDF_DOCUMENT document,
                                                       int objnum,
                                                       FPDF_BYTESTRING key,
                                                       FPDF_BYTESTRING value_source);

// 카탈로그 · 문서 정보(Info) 사전의 항목을 정한다. value_source 가 NULL 이면 지운다.
// Info 사전이 없는 문서는 PXEDoc_SetInfoEntry 가 0 을 돌려준다.
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetCatalogEntry(FPDF_DOCUMENT document,
                                                          FPDF_BYTESTRING key,
                                                          FPDF_BYTESTRING value_source);
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEDoc_SetInfoEntry(FPDF_DOCUMENT document,
                                                       FPDF_BYTESTRING key,
                                                       FPDF_BYTESTRING value_source);

// 쪽 사전 · 글꼴 사전 · 주석 사전의 객체 번호. 간접 객체가 아니면 0.
FPDF_EXPORT int FPDF_CALLCONV PXEPage_GetObjNum(FPDF_PAGE page);
FPDF_EXPORT int FPDF_CALLCONV PXEFont_GetObjNum(FPDF_FONT font);
FPDF_EXPORT int FPDF_CALLCONV PXEAnnot_GetObjNum(FPDF_ANNOTATION annot);

// 쪽의 /Annots 에 간접 객체 참조를 더한다. 사전의 /P 도 그 쪽으로 정한다.
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEPage_AddAnnotRef(FPDF_DOCUMENT document,
                                                       FPDF_PAGE page,
                                                       int objnum);

// 주석 사전의 항목(/C /IC /BS /CA /QuadPoints /InkList /L …)으로 표준 외형(/AP)을 만든다.
// 지원: Circle · Square · Highlight · Underline · StrikeOut · Squiggly · Ink · Text · Popup · FreeText 등
// PDFium 이 아는 종류. 모르는 종류면 0.
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEAnnot_GenerateAP(FPDF_DOCUMENT document,
                                                       int objnum);

// ---- 양식(판 2) ----

// 위젯 사전의 외형을 /V · /DA 로 만든다. type: 0 글상자, 1 콤보 상자, 2 목록 상자.
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEForm_GenerateAP(FPDF_DOCUMENT document,
                                                      int widget_objnum,
                                                      int type);

// 전체 이름(UTF-8)으로 필드를 찾아 값을 넣고 외형을 다시 만든다.
// 글상자 · 콤보: value. 목록: value 와 같은 항목을 고른다. 체크 상자: checked.
// 라디오: 내보내기 값이 value 인 단추를 고른다.
// 돌려줌: 1 넣음, 0 필드 없음, -1 지원하지 않는 종류.
FPDF_EXPORT int FPDF_CALLCONV PXEForm_SetValue(FPDF_DOCUMENT document,
                                              FPDF_BYTESTRING full_name,
                                              FPDF_WIDESTRING value,
                                              FPDF_BOOL checked);

// ---- 양식 만들기(판 3) ----

// 위젯 사전 원문(/FT /T /Rect /DA …)으로 새 필드를 만든다. 문서에 /AcroForm 이 없으면 만들고,
// 기본 글꼴(/Helv · /ZaDb)을 /DR 에 넣는다. 쪽의 /Annots 와 /AcroForm /Fields 에 잇고,
// 글상자(/Tx) · 선택(/Ch) 은 외형을 만든다(체크 상자는 원문의 /AP 를 그대로 쓴다).
// 돌려줌: 새 위젯 객체 번호, -2 같은 이름의 필드가 이미 있음, 0 실패.
FPDF_EXPORT int FPDF_CALLCONV PXEForm_AddField(FPDF_DOCUMENT document,
                                              FPDF_PAGE page,
                                              FPDF_BYTESTRING widget_source);

// /AcroForm /NeedAppearances 를 켜거나 끈다. 표준 글꼴로 그릴 수 없는 값(한글 등)을
// 뷰어가 다시 그리게 할 때 쓴다. /AcroForm 이 없으면 0.
FPDF_EXPORT FPDF_BOOL FPDF_CALLCONV PXEForm_SetNeedAppearances(FPDF_DOCUMENT document,
                                                              FPDF_BOOL need);

// ---- 가림(판 2) ----

// 쪽 내용에서 사각형(rects: left,bottom,right,top × count, 사용자 공간)과 겹치는 것을 실제로 지운다.
// - 글자: 글자 단위로 잘라 지운다(남는 글자는 원래 자리에 그대로 둔다). 세로쓰기 글자 객체는 통째로 지운다.
// - 그림: 겹친 화소를 fill_rgb(0xRRGGBB)로 칠해 새 그림으로 바꾼다(같은 그림을 쓰는 다른 자리는 그대로).
// - 경로: 그대로 둔다(덮는 상자는 호출하는 쪽이 그린다).
// - 겹치는 폼 XObject 안에 글자가 있으면 지우지 못하므로 -1 을 돌려주고 아무것도 바꾸지 않는다.
// 끝에 쪽 내용 스트림을 다시 만든다. 돌려줌: 지운 글자 수 + 칠한 그림 수(0 이상), 또는 -1.
FPDF_EXPORT int FPDF_CALLCONV PXEPage_Redact(FPDF_PAGE page,
                                            const float* rects,
                                            int count,
                                            unsigned int fill_rgb);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // PUBLIC_PXE_EXT_H_
