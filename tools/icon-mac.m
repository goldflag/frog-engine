// Draw the two peaks of the HUD mark at each macOS icon resolution.
#import <AppKit/AppKit.h>

static NSColor *rgb(unsigned color) {
    return [NSColor colorWithSRGBRed:((color >> 16) & 255) / 255.
                               green:((color >> 8) & 255) / 255.
                                blue:(color & 255) / 255. alpha:1.0];
}

static void peak(NSPoint points[6]) {
    NSBezierPath *p = [NSBezierPath bezierPath];
    for (int i = 0; i < 6; ++i) {
        NSPoint v = NSMakePoint(64 + (points[i].x - 65.5) * .715,
                               64 - (points[i].y - 62) * .715);
        if (i == 0) [p moveToPoint:v]; else [p lineToPoint:v];
    }
    [p closePath];
    [[[NSGradient alloc] initWithStartingColor:rgb(0x9ee952) endingColor:rgb(0xefff9a)]
        drawInBezierPath:p angle:90];
}

static BOOL draw(NSString *directory, int size, int scale) {
    int width = size * scale;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
        pixelsWide:width pixelsHigh:width bitsPerSample:8 samplesPerPixel:4
        hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:0 bitsPerPixel:0];
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    NSAffineTransform *t = [NSAffineTransform transform];
    [t scaleBy:width / 128.0];
    [t concat];
    NSBezierPath *base = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(10,10,108,108)
                                                      xRadius:25 yRadius:25];
    [[[NSGradient alloc] initWithStartingColor:rgb(0x0e1821) endingColor:rgb(0x274153)]
        drawInBezierPath:base angle:80];
    peak((NSPoint[]){{7,101},{57,21},{72,45},{62,61},{57,53},{26,101}});
    peak((NSPoint[]){{39,101},{83,33},{124,101},{103,101},{83,67},{61,101}});
    [NSGraphicsContext restoreGraphicsState];
    NSString *name = [NSString stringWithFormat:@"icon_%dx%d%@.png",size,size,scale == 1 ? @"" : @"@2x"];
    NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:[directory stringByAppendingPathComponent:name] atomically:YES];
}

int main(int argc, const char **argv) {
    if (argc != 2) return 2;
    @autoreleasepool {
        NSString *directory = [NSString stringWithUTF8String:argv[1]];
        for (int size = 16; size <= 512; size *= 2) {
            if (size == 64) continue;
            if (!draw(directory,size,1) || !draw(directory,size,2)) return 1;
        }
    }
    return 0;
}
