import AppKit
// A pair of display layers and a small four-point light on an indigo tile.
let base = URL(fileURLWithPath:CommandLine.arguments[1], isDirectory:true)
for pixels in [16,32,64,128,256,512,1024] {
    let rep=NSBitmapImageRep(bitmapDataPlanes:nil,pixelsWide:pixels,pixelsHigh:pixels,bitsPerSample:8,samplesPerPixel:4,hasAlpha:true,isPlanar:false,colorSpaceName:.deviceRGB,bytesPerRow:0,bitsPerPixel:0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current=NSGraphicsContext(bitmapImageRep:rep)
    let scale=CGFloat(pixels)/1024
    NSGraphicsContext.current!.cgContext.scaleBy(x:scale,y:scale)
    let outer=NSBezierPath(roundedRect:NSRect(x:95,y:95,width:834,height:834),xRadius:194,yRadius:194)
    let gradient=NSGradient(colors:[NSColor(srgbRed:0.10,green:0.13,blue:0.34,alpha:1),NSColor(srgbRed:0.22,green:0.27,blue:0.66,alpha:1),NSColor(srgbRed:0.17,green:0.55,blue:0.88,alpha:1)])!
    NSGraphicsContext.saveGraphicsState()
    let shadow=NSShadow();shadow.shadowOffset = NSSize(width:0,height:-16);shadow.shadowBlurRadius=22;shadow.shadowColor=NSColor.black.withAlphaComponent(0.24);shadow.set()
    NSColor.black.setFill();outer.fill()
    NSGraphicsContext.restoreGraphicsState()
    gradient.draw(in:outer, angle:63)
    NSColor.white.withAlphaComponent(0.35).setStroke();outer.lineWidth=5;outer.stroke()
    for (i,y) in [CGFloat(256),CGFloat(362)].enumerated() {
        let x=CGFloat(i==0 ? 228:318)
        let outline=NSBezierPath(roundedRect:NSRect(x:x,y:y,width:477,height:344),xRadius:61,yRadius:61)
        (i==0 ? NSColor(srgbRed:0.45,green:0.93,blue:1,alpha:0.86) : .white).setStroke()
        (i==0 ? NSColor(srgbRed:0.09,green:0.16,blue:0.39,alpha:1) : NSColor(srgbRed:0.26,green:0.41,blue:0.79,alpha:1)).setFill()
        outline.fill();outline.lineWidth=43;outline.stroke()
    }
    NSColor.white.setFill()
    let glint=NSBezierPath();glint.move(to:NSPoint(x:556,y:662))
    glint.curve(to:NSPoint(x:692,y:534),controlPoint1:NSPoint(x:579,y:563),controlPoint2:NSPoint(x:591,y:552))
    glint.curve(to:NSPoint(x:556,y:406),controlPoint1:NSPoint(x:591,y:515),controlPoint2:NSPoint(x:579,y:505))
    glint.curve(to:NSPoint(x:420,y:534),controlPoint1:NSPoint(x:534,y:505),controlPoint2:NSPoint(x:521,y:515))
    glint.curve(to:NSPoint(x:556,y:662),controlPoint1:NSPoint(x:521,y:552),controlPoint2:NSPoint(x:534,y:563))
    glint.fill()
    NSGraphicsContext.restoreGraphicsState()
    let data=rep.representation(using:.png,properties:[:])!
    for k in [1,2] where [16,32,128,256,512].contains(pixels/k) {
        let size=pixels/k
        try data.write(to:base.appendingPathComponent("icon_\(size)x\(size)\(k==2 ? "@2x":"").png"))
    }
}
