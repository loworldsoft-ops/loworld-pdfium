// 자체 확장(ext/)을 PDFium 소스 트리에 넣는다.
// fpdfsdk 소스 묶음에 넣으면 PDFium 과 같은 컴파일 설정 · 의존으로 빌드되어 내부 헤더를 그대로 쓸 수 있다.
// 사용: node scripts/inject-ext.mjs <pdfium 폴더> <build-info JSON>
import { copyFileSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const [pdfium, buildInfo] = process.argv.slice(2);
if (!pdfium || !buildInfo) {
  console.error('사용: node scripts/inject-ext.mjs <pdfium 폴더> <build-info JSON>');
  process.exit(1);
}
JSON.parse(buildInfo); // 잘못된 JSON 이면 여기서 멈춘다
const ext = join(dirname(fileURLToPath(import.meta.url)), '..', 'ext');

for (const f of readdirSync(join(ext, 'public'))) copyFileSync(join(ext, 'public', f), join(pdfium, 'public', f));
const sources = readdirSync(join(ext, 'fpdfsdk')).filter((f) => /\.(cpp|h)$/.test(f)).sort();
for (const f of sources) copyFileSync(join(ext, 'fpdfsdk', f), join(pdfium, 'fpdfsdk', f));

writeFileSync(
  join(pdfium, 'fpdfsdk', 'pxe_build_info.h'),
  `// 빌드 때 만들어진다. 고치지 않는다.\n#ifndef FPDFSDK_PXE_BUILD_INFO_H_\n#define FPDFSDK_PXE_BUILD_INFO_H_\n#define PXE_BUILD_INFO ${JSON.stringify(buildInfo)}\n#endif\n`,
);

const gnPath = join(pdfium, 'fpdfsdk', 'BUILD.gn');
const gn = readFileSync(gnPath, 'utf8');
const anchor = 'source_set("fpdfsdk") {\n  sources = [\n';
if (!gn.includes(anchor)) {
  console.error('fpdfsdk/BUILD.gn 의 모양이 바뀌었다. inject-ext.mjs 를 고쳐야 한다.');
  process.exit(2);
}
const list = [...sources, 'pxe_build_info.h'].map((f) => `    "${f}",\n`).join('');
writeFileSync(gnPath, gn.replace(anchor, anchor + list));
console.log(`[inject-ext] ${sources.length}개 파일을 넣었다: ${sources.join(', ')}`);
