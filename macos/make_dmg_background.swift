import CoreGraphics
import CoreText
import Foundation
import ImageIO

// Renders the DMG window background in the same visual language as the app:
// warm paper canvas, sheet-white card, vermilion seal accent and Songti title.
// Usage: make_dmg_background <output.png> <scale> <version>

let args = CommandLine.arguments
guard args.count >= 4, let scale = Double(args[2]) else {
    fputs("usage: make_dmg_background <output.png> <scale> <version>\n", stderr)
    exit(2)
}
let outURL = URL(fileURLWithPath: args[1])
let version = args[3]

let W: CGFloat = 720
let H: CGFloat = 460
let pxW = Int(W * CGFloat(scale))
let pxH = Int(H * CGFloat(scale))

guard let cs = CGColorSpace(name: CGColorSpace.sRGB),
      let ctx = CGContext(
        data: nil, width: pxW, height: pxH, bitsPerComponent: 8,
        bytesPerRow: 0, space: cs,
        bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)
else {
    fputs("cannot create bitmap context\n", stderr)
    exit(1)
}
ctx.interpolationQuality = .high
ctx.setAllowsAntialiasing(true)
ctx.setShouldAntialias(true)
ctx.scaleBy(x: CGFloat(scale), y: CGFloat(scale))

func rgb(_ hex: UInt32, _ alpha: CGFloat = 1) -> CGColor {
    CGColor(
        srgbRed: CGFloat((hex >> 16) & 0xFF) / 255,
        green: CGFloat((hex >> 8) & 0xFF) / 255,
        blue: CGFloat(hex & 0xFF) / 255,
        alpha: alpha)
}

let canvasTop = rgb(0xF6F2EA)
let canvasBottom = rgb(0xEFE9DD)
let sheet = rgb(0xFCFAF4)
let tint = rgb(0xEFE7D6)
let ink = rgb(0x1F1C17)
let inkSecondary = rgb(0x6B6558)
let inkTertiary = rgb(0x817967)
let hairline = rgb(0xE1DACA)
let accent = rgb(0xC0452A)
let sealInk = rgb(0xFFF6EC)

// Top-left design coordinates (y grows downward); convert to CG bottom-left.
func tl(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat) -> CGRect {
    CGRect(x: x, y: H - y - h, width: w, height: h)
}

func rounded(_ rect: CGRect, _ radius: CGFloat) -> CGPath {
    CGPath(roundedRect: rect, cornerWidth: radius, cornerHeight: radius, transform: nil)
}

// Paper canvas with a soft vertical wash and a very faint accent glow top-right.
if let wash = CGGradient(
    colorsSpace: cs, colors: [canvasTop, canvasBottom] as CFArray, locations: [0, 1]) {
    ctx.saveGState()
    ctx.clip(to: CGRect(x: 0, y: 0, width: W, height: H))
    ctx.drawLinearGradient(
        wash, start: CGPoint(x: 0, y: H), end: CGPoint(x: 0, y: 0), options: [])
    ctx.restoreGState()
}
if let glow = CGGradient(
    colorsSpace: cs,
    colors: [rgb(0xC0452A, 0.055), rgb(0xC0452A, 0.0)] as CFArray,
    locations: [0, 1]) {
    ctx.saveGState()
    ctx.drawRadialGradient(
        glow, startCenter: CGPoint(x: W - 88, y: H - 54), startRadius: 0,
        endCenter: CGPoint(x: W - 88, y: H - 54), endRadius: 250,
        options: [])
    ctx.restoreGState()
}

func lineFor(_ text: String, fontName: String, size: CGFloat, color: CGColor) -> CTLine {
    let font = CTFontCreateWithName(fontName as CFString, size, nil)
    let attrs: [NSAttributedString.Key: Any] = [
        NSAttributedString.Key(kCTFontAttributeName as String): font,
        NSAttributedString.Key(kCTForegroundColorAttributeName as String): color,
    ]
    return CTLineCreateWithAttributedString(NSAttributedString(string: text, attributes: attrs))
}

func metrics(_ line: CTLine) -> (width: CGFloat, ascent: CGFloat, descent: CGFloat) {
    var ascent: CGFloat = 0
    var descent: CGFloat = 0
    var leading: CGFloat = 0
    let width = CGFloat(CTLineGetTypographicBounds(line, &ascent, &descent, &leading))
    return (width, ascent, descent)
}

func drawText(
    _ text: String, font: String, size: CGFloat, color: CGColor,
    x: CGFloat, top: CGFloat
) {
    let line = lineFor(text, fontName: font, size: size, color: color)
    let m = metrics(line)
    ctx.textPosition = CGPoint(x: x, y: H - top - m.ascent)
    CTLineDraw(line, ctx)
}

func drawTextCentered(
    _ text: String, font: String, size: CGFloat, color: CGColor,
    centerX: CGFloat, centerYTop: CGFloat
) {
    let line = lineFor(text, fontName: font, size: size, color: color)
    let m = metrics(line)
    let baselineTop = centerYTop + (m.ascent - m.descent) / 2
    ctx.textPosition = CGPoint(x: centerX - m.width / 2, y: H - baselineTop)
    CTLineDraw(line, ctx)
}

// Header: seal mark + Songti wordmark + subtitle, echoing the main window.
let sealRect = tl(44, 34, 42, 42)
ctx.saveGState()
ctx.setShadow(offset: CGSize(width: 0, height: -2), blur: 5, color: rgb(0x2C180E, 0.18))
ctx.addPath(rounded(sealRect, 11))
ctx.setFillColor(accent)
ctx.fillPath()
ctx.restoreGState()
drawTextCentered("拓", font: "STSongti-SC-Black", size: 25, color: sealInk,
                 centerX: sealRect.midX, centerYTop: 34 + 21)

drawText("A7R3 一键注入", font: "STSongti-SC-Black", size: 28, color: ink, x: 100, top: 31)
drawText("拓展菜单 · 纯内存注入", font: "PingFangSC-Medium", size: 12.5,
         color: inkSecondary, x: 101, top: 71)

// Version pill at the top right.
let pillW: CGFloat = 76
let pillRect = tl(W - 44 - pillW, 45, pillW, 26)
ctx.addPath(rounded(pillRect, 13))
ctx.setFillColor(tint)
ctx.fillPath()
drawTextCentered("v\(version)", font: "PingFangSC-Semibold", size: 12, color: accent,
                 centerX: pillRect.midX, centerYTop: 45 + 13)

// Main drop card.
let card = tl(40, 116, 640, 252)
ctx.saveGState()
ctx.setShadow(offset: CGSize(width: 0, height: -6), blur: 16, color: rgb(0x1F1C17, 0.10))
ctx.addPath(rounded(card, 20))
ctx.setFillColor(sheet)
ctx.fillPath()
ctx.restoreGState()
ctx.addPath(rounded(card, 20))
ctx.setStrokeColor(hairline)
ctx.setLineWidth(1)
ctx.strokePath()

// Soft tinted stages behind the two Finder icons.
for cx in [188.0, 532.0] {
    let halo = CGRect(x: cx - 64, y: H - 240 - 64, width: 128, height: 128)
    ctx.addEllipse(in: halo)
    ctx.setFillColor(rgb(0xEFE7D6, 0.58))
    ctx.fillPath()
    ctx.addEllipse(in: halo.insetBy(dx: 0.5, dy: 0.5))
    ctx.setStrokeColor(rgb(0xE1DACA, 0.95))
    ctx.setLineWidth(1)
    ctx.strokePath()
}

// "拖入安装" pill above the arrow.
let hintW: CGFloat = 78
let hintRect = tl(360 - hintW / 2, 190, hintW, 26)
ctx.addPath(rounded(hintRect, 13))
ctx.setFillColor(tint)
ctx.fillPath()
drawTextCentered("拖入安装", font: "PingFangSC-Medium", size: 12.5, color: accent,
                 centerX: 360, centerYTop: 190 + 13)

// Slim arrow pointing from the app to the Applications folder.
ctx.saveGState()
ctx.setStrokeColor(rgb(0xC0452A, 0.88))
ctx.setLineWidth(2.4)
ctx.setLineCap(.round)
ctx.setLineJoin(.round)
let arrowY: CGFloat = H - 240
ctx.move(to: CGPoint(x: 288, y: arrowY))
ctx.addLine(to: CGPoint(x: 438, y: arrowY))
ctx.move(to: CGPoint(x: 423, y: arrowY + 14))
ctx.addLine(to: CGPoint(x: 438, y: arrowY))
ctx.addLine(to: CGPoint(x: 423, y: arrowY - 14))
ctx.strokePath()
ctx.restoreGState()

// Bottom instructions.
drawTextCentered("将左侧 App 拖到右侧「应用程序」文件夹", font: "PingFangSC-Semibold",
                 size: 15.5, color: ink, centerX: 360, centerYTop: 396)
drawTextCentered("安装后即可打开 · 纯内存注入，不写相机 Flash / NAND",
                 font: "PingFangSC-Regular", size: 12.5, color: inkSecondary,
                 centerX: 360, centerYTop: 424)

guard let image = ctx.makeImage(),
      let dest = CGImageDestinationCreateWithURL(outURL as CFURL, "public.png" as CFString, 1, nil)
else {
    fputs("cannot write \(outURL.path)\n", stderr)
    exit(1)
}
CGImageDestinationAddImage(dest, image, nil)
guard CGImageDestinationFinalize(dest) else {
    fputs("cannot finalize \(outURL.path)\n", stderr)
    exit(1)
}
print("Wrote \(outURL.path) (\(pxW)x\(pxH))")
