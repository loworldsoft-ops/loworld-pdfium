# loworld-pdfium

[PDFium](https://pdfium.googlesource.com/pdfium/) 최신판에 자체 확장 API(`PXE_*`)를 더해 WebAssembly 로 빌드하는 저장소다. 브라우저 PDF 편집기(`loworld-pdf`)의 엔진으로 쓴다.

## 무엇을 하나

- GitHub Actions(`.github/workflows/build.yml`)가 빌드한다. 이 PC에 emsdk · PDFium 을 설치하지 않는다.
- **최신을 따른다**: 매주 월요일(KST 03:00) 가장 최근 `chromium/NNNN` 가지를 확인해 새 리비전이면 빌드한다. 손으로 돌릴 때는 `main`(맨 끝)이나 가지 이름도 고를 수 있다.
- 결과는 Release 로 올린다. 이름은 `pdfium-<가지 번호>-<리비전 8자>-e<확장 해시 8자>`.
  - `engine.mjs` · `engine.wasm` — ES 모듈(`createEngine`) + WASM. 브라우저 · 워커 · Node 에서 뜬다
  - `exports.txt` — 내보낸 함수 목록(`FPDF*` · `FORM*` · `PXE*`)
  - `build-info.json` — PDFium 리비전, 확장 커밋, Emscripten 판
  - `THIRD_PARTY_NOTICES.txt` — 포함된 오픈소스 라이선스
  - `SHA256SUMS` — 받는 쪽이 대조한다
- `main` 채널 빌드는 pre-release 로 올린다. 편집기는 pre-release 가 아닌 것을 쓴다.

## 구성

| 경로 | 내용 |
|---|---|
| `ext/public/pxe_ext.h` | 확장 API 헤더. 빌드 때 `pdfium/public/` 에 복사된다 |
| `ext/fpdfsdk/*.cpp` | 확장 구현. `fpdfsdk` 소스 묶음에 넣어 PDFium 과 같은 설정으로 빌드한다 |
| `scripts/resolve-ref.sh` | 채널 → 가지 · 리비전 |
| `scripts/inject-ext.mjs` | 확장을 PDFium 소스 트리에 넣는다 |
| `scripts/link.sh` | `libpdfium.a` → `engine.mjs` + `engine.wasm` |
| `test/smoke.mjs` | 빌드 결과를 Node 에서 띄워 확장 함수를 확인한다 |

PDFium 받기 · 패치 · 설정 단계는 [bblanchon/pdfium-binaries](https://github.com/bblanchon/pdfium-binaries)(MIT)의 단계를 고정 커밋(`BUILDER_SHA`)으로 빌려 쓴다. 최신 PDFium 에서 그 단계가 깨지면 그 저장소의 최근 커밋으로 `BUILDER_SHA` 를 올린다.

## 확장 API

| 판 | 함수 | 내용 |
|---|---|---|
| 1 | `PXE_GetApiVersion` · `PXE_GetBuildInfo` | 확장 API 판 · 빌드 정보 JSON |
| 1 | `PXEDoc_SetLang` | 카탈로그 `/Lang` |
| 2 | `PXEDoc_AddObject` · `PXEDoc_AddStream` | PDF 문법 원문으로 간접 객체 · 스트림을 더한다 |
| 2 | `PXEDoc_SetDictEntry` · `PXEDoc_SetCatalogEntry` · `PXEDoc_SetInfoEntry` | 사전 항목을 정하거나 지운다(쪽 번호 표시 · 목차 · 문서 정보 등) |
| 2 | `PXEPage_GetObjNum` · `PXEFont_GetObjNum` · `PXEAnnot_GetObjNum` | 객체 번호(원문에서 `n 0 R` 로 가리키려고) |
| 2 | `PXEPage_AddAnnotRef` | 쪽 `/Annots` 에 주석 연결 |
| 2 | `PXEAnnot_GenerateAP` | 주석 사전으로 표준 외형(/AP) 생성 |
| 2 | `PXEForm_GenerateAP` · `PXEForm_SetValue` | 양식 위젯 외형 생성, 이름으로 필드 값 넣기 |
| 3 | `PXEForm_AddField` · `PXEForm_SetNeedAppearances` | 새 양식 필드(AcroForm 이 없으면 만듦), 뷰어가 외형을 다시 그리게 하기 |
| 2 | `PXEPage_Redact` | 실제 가림: 글자 단위 삭제, 그림 화소 칠하기, 폼 안 글자는 거부 |

PDFium 최신판에 이미 있는 것은 새로 만들지 않는다: 새 글꼴 서브셋 저장(`FPDF_SaveAsCopy` 의 `FPDF_SUBSET_NEW_FONTS`), 참조되지 않는 옛 객체를 저장하지 않는 것(전체 저장 시).

PDFium 내부 API 는 리비전마다 바뀐다. 매주 빌드가 실패하면 확장이 쓰는 내부 API 가 바뀐 것이니, 실패한 단계의 로그를 보고 `ext/` 를 고친다.

## 라이선스

이 저장소의 코드는 MIT. 빌드 결과에는 PDFium(BSD-3-Clause)과 그 의존 라이브러리가 들어 있으며 고지는 `THIRD_PARTY_NOTICES.txt` 에 있다.
