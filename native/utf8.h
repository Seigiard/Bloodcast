#pragma once
static NSString *text_of(const uint8_t *bytes, size_t len) {
    return [[NSString alloc] initWithBytes:bytes length:len encoding:NSUTF8StringEncoding];
}

// Writes `text` as UTF-8. Returns the byte count, or 0 when there is none or it does not fit.
static uint64_t put_text(NSString *text, uint8_t *out, size_t cap) {
    NSData *d = [text dataUsingEncoding:NSUTF8StringEncoding];
    if (!d || d.length > cap) return 0;
    memcpy(out, d.bytes, d.length);
    return d.length;
}
