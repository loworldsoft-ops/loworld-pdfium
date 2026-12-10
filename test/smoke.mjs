// 빌드 결과를 Node 에서 띄워 확장 함수가 들어 있고 동작하는지 본다.
// 사용: node test/smoke.mjs <dist 폴더>
import { pathToFileURL } from 'node:url';
import { join, resolve } from 'node:path';
import assert from 'node:assert/strict';

const dist = resolve(process.argv[2] ?? 'dist');
const { default: createEngine } = await import(pathToFileURL(join(dist, 'engine.mjs')).href);
const m = await createEngine();
const N = 'number';
const S = 'string';
const call = (name, ret, args = [], vals = []) => m.ccall(name, ret, args, vals);

function wide(text) {
  const ptr = m._malloc((text.length + 1) * 2);
  m.stringToUTF16(text, ptr, (text.length + 1) * 2);
  return ptr;
}

function pageText(doc, index) {
  const page = call('FPDF_LoadPage', N, [N, N], [doc, index]);
  const tp = call('FPDFText_LoadPage', N, [N], [page]);
  const count = call('FPDFText_CountChars', N, [N], [tp]);
  const buf = m._malloc((count + 1) * 2);
  call('FPDFText_GetText', N, [N, N, N, N], [tp, 0, count, buf]);
  const text = m.UTF16ToString(buf);
  m._free(buf);
  call('FPDFText_ClosePage', null, [N], [tp]);
  call('FPDF_ClosePage', null, [N], [page]);
  return text;
}

/** 글자 i 의 상자 [left,bottom,right,top] */
function charBox(tp, i) {
  const p = m._malloc(32);
  call('FPDFText_GetCharBox', N, [N, N, N, N, N, N], [tp, i, p, p + 8, p + 16, p + 24]);
  const [l, r, b, t] = Array.from(m.HEAPF64.subarray(p / 8, p / 8 + 4));
  m._free(p);
  return [l, b, r, t];
}

function save(doc, flags) {
  const chunks = [];
  const write = m.addFunction((_self, data, size) => {
    chunks.push(m.HEAPU8.slice(data, data + size));
    return 1;
  }, 'iiii');
  const fw = m._malloc(8);
  m.HEAP32[fw / 4] = 1;
  m.HEAP32[fw / 4 + 1] = write;
  const ok = call('FPDF_SaveAsCopy', N, [N, N, N], [doc, fw, flags]);
  m._free(fw);
  m.removeFunction(write);
  assert.equal(ok, 1, 'FPDF_SaveAsCopy');
  const out = new Uint8Array(chunks.reduce((n, c) => n + c.length, 0));
  let at = 0;
  for (const c of chunks) { out.set(c, at); at += c.length; }
  return out;
}

function load(bytes) {
  const ptr = m._malloc(bytes.length);
  m.HEAPU8.set(bytes, ptr);
  const doc = call('FPDF_LoadMemDocument64', N, [N, N, N], [ptr, bytes.length, 0]);
  assert.ok(doc, `열기 실패: ${call('FPDF_GetLastError', N)}`);
  return { doc, ptr };
}

call('FPDF_InitLibrary', null);
assert.equal(call('PXE_GetApiVersion', N), 3);
const info = JSON.parse(m.UTF8ToString(call('PXE_GetBuildInfo', N)));
assert.ok(info.pdfium, 'build info 에 pdfium 리비전이 있어야 한다');

// 1. 글자가 있는 문서를 만든다
const doc = call('FPDF_CreateNewDocument', N);
const page = call('FPDFPage_New', N, [N, N, N, N], [doc, 0, 595, 842]);
const textObj = call('FPDFPageObj_NewTextObj', N, [N, S, N], [doc, 'Helvetica', 24]);
const w = wide('HELLO SECRET WORLD');
assert.equal(call('FPDFText_SetText', N, [N, N], [textObj, w]), 1);
m._free(w);
call('FPDFPageObj_Transform', null, [N, N, N, N, N, N, N], [textObj, 1, 0, 0, 1, 72, 700]);
call('FPDFPage_InsertObject', null, [N, N], [page, textObj]);
assert.equal(call('FPDFPage_GenerateContent', N, [N], [page]), 1);

// 2. "SECRET" 의 자리를 글자 상자로 찾아 가린다
const tp = call('FPDFText_LoadPage', N, [N], [page]);
const first = charBox(tp, 6);
const last = charBox(tp, 11);
call('FPDFText_ClosePage', null, [N], [tp]);
// 좌우는 글자 상자 안쪽으로 잡는다. 바깥으로 넓히면 앞뒤 공백의 전진 폭과 겹쳐 공백까지 센다.
const rect = [first[0] + 0.2, Math.min(first[1], last[1]) - 1, last[2] - 0.2, Math.max(first[3], last[3]) + 1];
const rp = m._malloc(16);
m.HEAPF32.set(rect, rp / 4);
const affected = call('PXEPage_Redact', N, [N, N, N, N], [page, rp, 1, 0x000000]);
m._free(rp);
assert.equal(affected, 6, `가린 글자 수: ${affected}`);

// 3. 주석(사각형)을 원문으로 더하고 외형을 만든다
const annot = call('PXEDoc_AddObject', N, [N, S], [doc, '<< /Type /Annot /Subtype /Square /Rect [60 680 300 740] /C [1 0 0] /BS << /W 2 >> /F 4 >>']);
assert.ok(annot > 0, 'PXEDoc_AddObject');
assert.equal(call('PXEPage_AddAnnotRef', N, [N, N, N], [doc, page, annot]), 1);
assert.equal(call('PXEAnnot_GenerateAP', N, [N, N], [doc, annot]), 1);

// 3-1. 양식 필드 만들기(판 3): 새 이름은 객체 번호, 같은 이름은 -2
const widget = '<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /Rect [60 600 260 624] /DA (/Helv 0 Tf 0 g) /F 4 >>';
const fieldNum = call('PXEForm_AddField', N, [N, N, S], [doc, page, widget]);
assert.ok(fieldNum > 0, `PXEForm_AddField: ${fieldNum}`);
assert.equal(call('PXEForm_AddField', N, [N, N, S], [doc, page, widget]), -2);
const wv = m._malloc(32);
m.stringToUTF16('hello', wv, 32);
assert.equal(call('PXEForm_SetValue', N, [N, S, N, N], [doc, 'name', wv, 0]), 1);
m._free(wv);
assert.equal(call('PXEForm_SetNeedAppearances', N, [N, N], [doc, 1]), 1);

// 4. 쪽 번호 표시 · 언어
assert.equal(call('PXEDoc_SetCatalogEntry', N, [N, S, S], [doc, 'PageLabels', '<< /Nums [0 << /S /r /P <FEFF0041002D> >>] >>']), 1);
assert.equal(call('PXEDoc_SetLang', N, [N, S], [doc, 'ko-KR']), 1);
assert.equal(call('PXEDoc_SetLang', N, [N, S], [0, 'ko-KR']), 0);
call('FPDF_ClosePage', null, [N], [page]);

// 5. 저장(전체 저장 + 새 글꼴 서브셋) → 다시 열어 확인
const bytes = save(doc, 2 | 8);
call('FPDF_CloseDocument', null, [N], [doc]);
const raw = Buffer.from(bytes).toString('latin1');
// 내용 스트림은 압축될 수 있으므로 바이트 검사가 아니라 다시 열어 글자를 뽑아 확인한다(아래)
assert.ok(raw.includes('/NeedAppearances true') && raw.includes('/AcroForm'), '양식 사전이 저장되지 않았다');
assert.ok(raw.includes('(hello)'), '필드 값이 저장되지 않았다');

const again = load(bytes);
const text = pageText(again.doc, 0);
// 남은 조각은 원래 자리 · 간격 그대로여야 한다(글자 사이가 벌어지면 추출이 'WO RL D' 처럼 끊긴다)
assert.ok(/HELLO\s+WORLD/.test(text.trim()) && text.split('HELLO').length === 2, `남은 글자: ${text}`);
assert.ok(!/S\s*E\s*C\s*R\s*E\s*T/.test(text), `가린 글자가 남았다: ${text}`);
const p2 = call('FPDF_LoadPage', N, [N, N], [again.doc, 0]);
assert.equal(call('FPDFPage_GetAnnotCount', N, [N], [p2]), 2);
call('FPDF_ClosePage', null, [N], [p2]);
const labelBuf = m._malloc(64);
const labelLen = call('FPDF_GetPageLabel', N, [N, N, N, N], [again.doc, 0, labelBuf, 64]);
const label = labelLen > 2 ? m.UTF16ToString(labelBuf) : '';
m._free(labelBuf);
assert.equal(label, 'A-i');
call('FPDF_CloseDocument', null, [N], [again.doc]);
m._free(again.ptr);
call('FPDF_DestroyLibrary', null);
console.log('smoke ok', { api: 3, redacted: affected, text, label, bytes: bytes.length, info });
