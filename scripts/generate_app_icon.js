// SVG를 바꾼 뒤에만 Node.js와 sharp로 실행한다. 앱 빌드는 저장소의 ICO를 그대로 쓴다.
const fs = require("node:fs");
const path = require("node:path");
const sharp = require("sharp");

const asset = path.join(__dirname, "../assets/workspace-cleaner");
const sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256];

async function generate() {
    const source = await sharp(asset + ".svg").png().toBuffer();
    const frames = await Promise.all(sizes.map(size =>
        sharp(source).resize(size, size).png().toBuffer()
    ));

    // ICONDIR 뒤에 크기별 ICONDIRENTRY와 투명 PNG를 차례대로 놓는다.
    const header = Buffer.alloc(6 + 16 * frames.length);
    header.writeUInt16LE(1, 2);
    header.writeUInt16LE(frames.length, 4);
    let offset = header.length;
    frames.forEach((frame, index) => {
        const entry = 6 + 16 * index;
        const size = sizes[index] === 256 ? 0 : sizes[index];
        header[entry] = header[entry + 1] = size;
        header.writeUInt16LE(1, entry + 4);
        header.writeUInt16LE(32, entry + 6);
        header.writeUInt32LE(frame.length, entry + 8);
        header.writeUInt32LE(offset, entry + 12);
        offset += frame.length;
    });
    fs.writeFileSync(asset + ".ico", Buffer.concat([header, ...frames]));
}

generate().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
