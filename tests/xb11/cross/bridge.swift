let text = "XB11 Foundation"
let bytes: [UInt8] = [88, 66, 49, 49]
let length = text.withCString { pointer in
    bytes.withUnsafeBufferPointer { buffer in
        xb_check_string(pointer, buffer.baseAddress!, UInt(buffer.count))
    }
}
if length == 15 {
    print("XB11_BRIDGE_OK")
}
