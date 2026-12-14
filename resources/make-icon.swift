import AppKit
import CoreGraphics

// Icône TornaDAW : fond noir (forme d'icône macOS), tourbillon de 5 barres blanches arrondies
let size = 1024
let out = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "icon.png"
let cs = CGColorSpaceCreateDeviceRGB()
guard let ctx = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: 0, space: cs,
                          bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { exit(1) }
ctx.clear(CGRect(x: 0, y: 0, width: size, height: size))

// fond : carré arrondi 824 px centré (grille des icônes macOS), noir, fin liseré gris très sombre
let inset: CGFloat = 100
let bg = CGRect(x: inset, y: inset, width: CGFloat(size) - 2 * inset, height: CGFloat(size) - 2 * inset)
let bgPath = CGPath(roundedRect: bg, cornerWidth: 186, cornerHeight: 186, transform: nil)
ctx.addPath(bgPath)
ctx.setFillColor(CGColor(red: 0.02, green: 0.02, blue: 0.025, alpha: 1))
ctx.fillPath()
ctx.addPath(CGPath(roundedRect: bg.insetBy(dx: 2, dy: 2), cornerWidth: 184, cornerHeight: 184, transform: nil))
ctx.setStrokeColor(CGColor(red: 1, green: 1, blue: 1, alpha: 0.10))
ctx.setLineWidth(4)
ctx.strokePath()

// tourbillon : 5 barres de haut en bas, de plus en plus courtes, légèrement décalées (tornade / égaliseur)
let widths: [CGFloat] = [500, 400, 300, 210, 120]
let offsets: [CGFloat] = [-10, 22, -6, 26, 6]
let barH: CGFloat = 50, gap: CGFloat = 30
let total = CGFloat(widths.count) * barH + CGFloat(widths.count - 1) * gap
var y = CGFloat(size) / 2 + total / 2 - barH       // CoreGraphics : y vers le haut ; première barre en haut
ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
for (i, w) in widths.enumerated() {
    let x = CGFloat(size) / 2 - w / 2 + offsets[i]
    ctx.addPath(CGPath(roundedRect: CGRect(x: x, y: y, width: w, height: barH), cornerWidth: barH / 2, cornerHeight: barH / 2, transform: nil))
    ctx.fillPath()
    y -= barH + gap
}

guard let img = ctx.makeImage() else { exit(1) }
let rep = NSBitmapImageRep(cgImage: img)
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
print("ecrit \(out)")
