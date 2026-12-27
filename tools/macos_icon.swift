// Makes the icon for macOS: swiftc tools/macos_icon.swift && ./macos_icon <picture.png> <icon.png> <size>
import AppKit
// The picture inside the shape that macOS gives to its icons: 824 of 1024 pixels, with round corners and a soft shadow.
let a = CommandLine.arguments
let source = NSImage(contentsOfFile: a[1])!, size = Int(a[3])!
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
let context = NSGraphicsContext(bitmapImageRep: rep)!
NSGraphicsContext.current = context
context.imageInterpolation = .high
let c = context.cgContext, k = CGFloat(size) / 1024
c.scaleBy(x: k, y: k)
let square = CGRect(x: 100, y: 100, width: 824, height: 824)
// a corner that begins gently, as Apple's do ("continuous")
let path = CGMutablePath(); let n = 400; let half = 412.0, r = 230.0
func corner(_ t: Double) -> (Double, Double) { let p = 2.55; let x = pow(cos(t), 2 / p), y = pow(sin(t), 2 / p); return (half - r + r * x, half - r + r * y) }
for q in 0..<4 { for i in 0...n {
  let (x, y) = corner(Double(i) / Double(n) * .pi / 2)
  let (u, v) = q == 0 ? (x, y) : q == 1 ? (-y, x) : q == 2 ? (-x, -y) : (y, -x)
  let at = CGPoint(x: 512 + u, y: 512 + v)
  if q == 0 && i == 0 { path.move(to: at) } else { path.addLine(to: at) }
} }
path.closeSubpath()
c.saveGState()
c.setShadow(offset: CGSize(width: 0, height: -10 * k), blur: 20 * k, color: CGColor(gray: 0, alpha: 0.3))
c.setFillColor(CGColor(gray: 0, alpha: 1)); c.addPath(path); c.fillPath()
c.restoreGState()
c.addPath(path); c.clip()
source.draw(in: square, from: .zero, operation: .copy, fraction: 1)
NSGraphicsContext.current!.flushGraphics()
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[2]))
