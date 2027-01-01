import Foundation

let value = NSString(string: "XB11 Foundation")
let bytes = Data([88, 66, 49, 49])
if value.length == 15 && value.hasPrefix("XB11") &&
    String(data: bytes, encoding: .utf8) == "XB11" {
    print("XCODEBRIDGE_XB11_FOUNDATION_OK")
}
