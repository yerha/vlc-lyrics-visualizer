#import <CoreImage/CoreImage.h>
#import <ImageIO/ImageIO.h>

#include "cover.h"
#include <math.h>

int CoverImagesCreate(const unsigned char *data, size_t size,
                      CGImageRef *cover, CGImageRef *background)
{
    *cover = NULL;
    *background = NULL;
    if (data == NULL || size == 0)
        return -1;

    @autoreleasepool
    {
        CFDataRef bytes = CFDataCreate(kCFAllocatorDefault, data, (CFIndex)size);
        if (bytes == NULL)
            return -2;
        CGImageSourceRef source = CGImageSourceCreateWithData(bytes, NULL);
        CFRelease(bytes);
        if (source == NULL)
            return -2;
        CGImageRef image = CGImageSourceCreateImageAtIndex(source, 0, NULL);
        CFRelease(source);
        if (image == NULL)
            return -2;
        *cover = image;

        const double target_width = 1280.0;
        const double target_height = 720.0;
        CIImage *input = [CIImage imageWithCGImage:image];
        CGRect extent = input.extent;
        if (extent.size.width <= 0 || extent.size.height <= 0)
            return 0;
        CGFloat scale = (CGFloat)fmax(target_width / extent.size.width,
                                      target_height / extent.size.height);
        CIImage *scaled = [input imageByApplyingTransform:
            CGAffineTransformMakeScale(scale, scale)];
        CGRect scaled_extent = scaled.extent;
        CGRect crop = CGRectMake(
            scaled_extent.origin.x + (scaled_extent.size.width - target_width) / 2.0,
            scaled_extent.origin.y + (scaled_extent.size.height - target_height) / 2.0,
            target_width, target_height);
        CIImage *cropped = [scaled imageByCroppingToRect:crop];
        CIImage *clamped = [cropped imageByClampingToExtent];
        CIFilter *blur = [CIFilter filterWithName:@"CIGaussianBlur"];
        [blur setValue:clamped forKey:kCIInputImageKey];
        [blur setValue:@68.0 forKey:kCIInputRadiusKey];
        CIImage *blurred = [blur outputImage];
        CIContext *context = [CIContext contextWithOptions:nil];
        CGImageRef image_out = [context createCGImage:blurred fromRect:crop];
        if (image_out != NULL)
            *background = image_out;
    }
    return 0;
}
