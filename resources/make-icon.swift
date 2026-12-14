import AppKit
import CoreGraphics

// PushDJ icon: one lit Push 2 pad, slightly 3D, on a dark macOS icon background.
// Usage: swift resources/make-icon.swift resources/PushDJ-icon.png
let size = 1024
let out = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "icon.png"
let cs = CGColorSpaceCreateDeviceRGB()
guard let ctx = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: 0, space: cs,
                          bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { exit(1) }
ctx.clear(CGRect(x: 0, y: 0, width: size, height: size))

func rgb(_ hex: UInt32, _ a: CGFloat = 1) -> CGColor {
    CGColor(red: CGFloat((hex >> 16) & 0xff) / 255, green: CGFloat((hex >> 8) & 0xff) / 255, blue: CGFloat(hex & 0xff) / 255, alpha: a)
}
func rounded(_ r: CGRect, _ radius: CGFloat) -> CGPath { CGPath(roundedRect: r, cornerWidth: radius, cornerHeight: radius, transform: nil) }
func linear(_ path: CGPath, _ colors: [CGColor], from: CGPoint, to: CGPoint) {
    ctx.saveGState(); ctx.addPath(path); ctx.clip()
    let g = CGGradient(colorsSpace: cs, colors: colors as CFArray, locations: nil)!
    ctx.drawLinearGradient(g, start: from, end: to, options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
    ctx.restoreGState()
}

// ---- background: 824 px rounded square (macOS icon grid), dark slate like the Push body ----
let bg = CGRect(x: 100, y: 100, width: 824, height: 824)
let bgPath = rounded(bg, 186)
ctx.saveGState()
ctx.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: rgb(0x000000, 0.45))
ctx.addPath(bgPath); ctx.setFillColor(rgb(0x1b1d21)); ctx.fillPath()
ctx.restoreGState()
linear(bgPath, [rgb(0x34373d), rgb(0x1c1e22), rgb(0x121316)], from: CGPoint(x: 512, y: 924), to: CGPoint(x: 512, y: 100))
ctx.addPath(rounded(bg.insetBy(dx: 3, dy: 3), 183))
ctx.setStrokeColor(rgb(0xffffff, 0.08)); ctx.setLineWidth(4); ctx.strokePath()

// ---- the pad ----
let accent: UInt32 = 0xf2a03d                 // PushDJ orange (Theme::accent)
let padSize: CGFloat = 470, depth: CGFloat = 30, radius: CGFloat = 64
let top = CGRect(x: 512 - padSize / 2, y: 512 - padSize / 2 + depth / 2, width: padSize, height: padSize)
let base = top.offsetBy(dx: 0, dy: -depth)
let topPath = rounded(top, radius), basePath = rounded(base, radius)

// light spilling onto the body around the pad
ctx.saveGState()
ctx.setShadow(offset: .zero, blur: 150, color: rgb(accent, 0.8))
ctx.addPath(basePath); ctx.setFillColor(rgb(accent, 0.9)); ctx.fillPath()
ctx.restoreGState()

// cast shadow under the pad
ctx.saveGState()
ctx.setShadow(offset: CGSize(width: 0, height: -26), blur: 38, color: rgb(0x000000, 0.7))
ctx.addPath(basePath); ctx.setFillColor(rgb(0x6e3d0c)); ctx.fillPath()
ctx.restoreGState()

// pad thickness (side wall), darker towards the bottom
let side = CGMutablePath(); side.addPath(basePath); side.addPath(topPath)
linear(side, [rgb(0xb7661c), rgb(0x7a420f)], from: CGPoint(x: 512, y: top.minY + 40), to: CGPoint(x: 512, y: base.minY))

// top face: lit from inside, brighter at the top
linear(topPath, [rgb(0xffb95c), rgb(accent), rgb(0xd9731a)], from: CGPoint(x: 512, y: top.maxY), to: CGPoint(x: 512, y: top.minY))

// glow of the LED in the middle of the pad
ctx.saveGState(); ctx.addPath(topPath); ctx.clip()
let glow = CGGradient(colorsSpace: cs, colors: [rgb(0xfff0d0, 0.38), rgb(0xffd9a0, 0.0)] as CFArray, locations: [0, 1])!
ctx.drawRadialGradient(glow, startCenter: CGPoint(x: 512, y: top.midY + 20), startRadius: 0,
                       endCenter: CGPoint(x: 512, y: top.midY + 20), endRadius: padSize * 0.55, options: [])
ctx.restoreGState()

// soft sheen on the upper half, like the satin rubber of a Push pad
let sheen = rounded(top.insetBy(dx: 14, dy: 14), radius - 12)
ctx.saveGState(); ctx.addPath(sheen); ctx.clip()
let s = CGGradient(colorsSpace: cs, colors: [rgb(0xffffff, 0.26), rgb(0xffffff, 0.0)] as CFArray, locations: [0, 1])!
ctx.drawLinearGradient(s, start: CGPoint(x: 512, y: top.maxY), end: CGPoint(x: 512, y: top.midY + 30), options: [])
ctx.restoreGState()

// rims: light on top edge, darker line where the face meets the wall
ctx.addPath(rounded(top.insetBy(dx: 2, dy: 2), radius - 2))
ctx.setStrokeColor(rgb(0xffe2b0, 0.55)); ctx.setLineWidth(4); ctx.strokePath()
ctx.addPath(topPath)
ctx.setStrokeColor(rgb(0x7a420f, 0.35)); ctx.setLineWidth(2); ctx.strokePath()

guard let img = ctx.makeImage() else { exit(1) }
let rep = NSBitmapImageRep(cgImage: img)
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
print("wrote \(out)")
