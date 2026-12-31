// Makes the icons of all systems but macOS (see macos_icon.swift) from the square picture:
//   swiftc -O tools/make_icons.swift -o build/make_icons && build/make_icons .
// Windows, Linux and old launchers of Android get the picture in the shape of a squircle, whose corners are clear. Android cuts out its
// own shape from a layer, of which it shows about the middle two thirds. So there the picture is smaller, and its sky goes on around it.
import AppKit
import CoreImage

let root = CommandLine.arguments[1]
let master = NSImage(contentsOfFile: root + "/assets/icons/vexxed.png")!.cgImage(forProposedRect: nil, context: nil, hints: nil)!

func draw(_ size: Int, _ paint: (CGContext, CGFloat) -> Void) -> Data {
  let space = CGColorSpace(name: CGColorSpace.sRGB)!
  let c = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: 0, space: space, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
  c.interpolationQuality = .high
  paint(c, CGFloat(size))
  return NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])!
}

// |x|^5 + |y|^5 = 1
func squircle(_ size: CGFloat) -> CGPath {
  let path = CGMutablePath(), half = Double(size) / 2, steps = 720
  for i in 0..<steps {
    let t = Double(i) / Double(steps) * 2 * .pi, x = cos(t), y = sin(t)
    let at = CGPoint(x: half + half * copysign(pow(abs(x), 0.4), x), y: half + half * copysign(pow(abs(y), 0.4), y))
    if i == 0 { path.move(to: at) } else { path.addLine(to: at) }
  }
  path.closeSubpath()
  return path
}

func shaped(_ size: Int) -> Data {
  draw(size) { c, s in
    c.addPath(squircle(s))
    c.clip()
    c.draw(master, in: CGRect(x: 0, y: 0, width: s, height: s))
  }
}

func save(_ data: Data, _ path: String) {
  let file = URL(fileURLWithPath: root + "/" + path)
  try! FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
  try! data.write(to: file)
}

let sizes = [16, 24, 32, 48, 64, 128, 256, 512]
for size in sizes { save(shaped(size), "assets/icons/vexxed-\(size).png") }

// An .ico is a list of pictures, here each a whole .png.
var head = Data(), body = Data()
func add(_ value: Int, bytes: Int) { for i in 0..<bytes { head.append(UInt8(value >> (8 * i) & 255)) } }
let inside = sizes.filter { $0 <= 256 }
add(0, bytes: 2); add(1, bytes: 2); add(inside.count, bytes: 2)
for size in inside {
  let png = shaped(size)
  add(size & 255, bytes: 1); add(size & 255, bytes: 1); add(0, bytes: 2); add(1, bytes: 2); add(32, bytes: 2)
  add(png.count, bytes: 4); add(6 + 16 * inside.count + body.count, bytes: 4)
  body.append(png)
}
save(head + body, "assets/icons/vexxed.ico")

// The sky around the picture: its edges, blurred, twice as large as the picture. And the picture with a soft edge.
let ci = CIContext(), whole = CIImage(cgImage: master), width = CGFloat(master.width)
let sky = ci.createCGImage(whole.clampedToExtent().applyingGaussianBlur(sigma: 45), from: CGRect(x: -width / 2, y: -width / 2, width: 2 * width, height: 2 * width))!
let soft: CGImage = {
  let frame = CGRect(x: 0, y: 0, width: width, height: width), edge: CGFloat = 40 // the horn begins at 60
  let mask = CIImage(color: .white).cropped(to: frame.insetBy(dx: edge / 2, dy: edge / 2)).composited(over: CIImage(color: .black)).cropped(to: frame.insetBy(dx: -edge, dy: -edge)).applyingGaussianBlur(sigma: 7)
  return ci.createCGImage(whole.applyingFilter("CIBlendWithMask", parameters: ["inputBackgroundImage": CIImage.empty(), "inputMaskImage": mask]), from: frame)!
}()

let res = "android/app/src/main/res/"
for (name, scale) in [("mdpi", 1.0), ("hdpi", 1.5), ("xhdpi", 2.0), ("xxhdpi", 3.0), ("xxxhdpi", 4.0)] {
  save(shaped(Int(48 * scale)), res + "mipmap-\(name)/ic_launcher.png")
  save(draw(Int(108 * scale)) { c, s in
    let side = s * 62 / 108, from = (s - side) / 2 // the claws stay inside of a round shape, too
    let around = 2 * side
    c.draw(sky, in: CGRect(x: (s - around) / 2, y: (s - around) / 2, width: around, height: around))
    c.draw(soft, in: CGRect(x: from, y: from, width: side, height: side))
  }, res + "mipmap-\(name)/ic_launcher_picture.png")
}
