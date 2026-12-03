import Foundation
import XB5CBridge

@frozen
public struct XB5LayoutRecord {
    public var integer: Int64
    public var flag: UInt8
    public var decimal: Double
    public init(integer: Int64, flag: UInt8, decimal: Double) {
        self.integer = integer
        self.flag = flag
        self.decimal = decimal
    }
}

@frozen
public struct XB5NestedRecord {
    public var prefix: UInt32
    public var payload: XB5LayoutRecord
    public init(prefix: UInt32, payload: XB5LayoutRecord) {
        self.prefix = prefix
        self.payload = payload
    }
}

@inline(never)
public func xb5_signed_pair(_ lhs: Int64, _ rhs: Int64) -> Int64 {
    lhs &+ rhs
}

@inline(never)
public func xb5_float_pair(_ lhs: Float, _ rhs: Double) -> Double {
    Double(lhs) * rhs + 0.25
}

@inline(never)
public func xb5_record_round_trip(_ value: XB5LayoutRecord) -> XB5LayoutRecord {
    XB5LayoutRecord(integer: value.integer &+ 1, flag: value.flag ^ 1, decimal: value.decimal + 0.5)
}

@_cdecl("xb5_swift_c_entry")
public func xb5_swift_c_entry(_ value: Int64) -> Int64 {
    value &+ 1
}

func layout<T>(_ type: T.Type) -> [String: Int] {
    ["size": MemoryLayout<T>.size,
     "stride": MemoryLayout<T>.stride,
     "alignment": MemoryLayout<T>.alignment]
}

let signedResult = xb5_signed_pair(-19, 7)
let floatResult = xb5_float_pair(1.5, 2.0)
let original = XB5LayoutRecord(integer: 40, flag: 1, decimal: 2.5)
let transformed = xb5_record_round_trip(original)
let cToSwiftResult = xb5_c_call_swift(41)
let swiftToCResult = xb5_c_add_one(41)

let checks: [String: Bool] = [
    "integer_call": signedResult == -12,
    "float_call": floatResult == 3.25,
    "record_round_trip": transformed.integer == 41 && transformed.flag == 0 && transformed.decimal == 3.0,
    "c_to_swift": cToSwiftResult == 42,
    "swift_to_c": swiftToCResult == 42
]

let layoutData: [String: [String: Int]] = [
    "Int64": layout(Int64.self),
    "UInt64": layout(UInt64.self),
    "Float": layout(Float.self),
    "Double": layout(Double.self),
    "Bool": layout(Bool.self),
    "XB5LayoutRecord": layout(XB5LayoutRecord.self).merging([
        "integer_offset": MemoryLayout<XB5LayoutRecord>.offset(of: \.integer) ?? -1,
        "flag_offset": MemoryLayout<XB5LayoutRecord>.offset(of: \.flag) ?? -1,
        "decimal_offset": MemoryLayout<XB5LayoutRecord>.offset(of: \.decimal) ?? -1
    ]) { _, new in new },
    "XB5NestedRecord": layout(XB5NestedRecord.self).merging([
        "prefix_offset": MemoryLayout<XB5NestedRecord>.offset(of: \.prefix) ?? -1,
        "payload_offset": MemoryLayout<XB5NestedRecord>.offset(of: \.payload) ?? -1
    ]) { _, new in new }
]

let report: [String: Any] = [
    "schema_version": 1,
    "pointer_width_bits": MemoryLayout<Int>.size * 8,
    "layout": layoutData,
    "results": [
        "integer_call": signedResult,
        "float_call": floatResult,
        "record_integer": transformed.integer,
        "record_flag": transformed.flag,
        "record_decimal": transformed.decimal,
        "c_to_swift": cToSwiftResult,
        "swift_to_c": swiftToCResult
    ],
    "checks": checks
]

precondition(checks.values.allSatisfy { $0 }, "XB5 Swift ABI behavior probe failed")
let data = try JSONSerialization.data(withJSONObject: report, options: [.sortedKeys])
print(String(data: data, encoding: .utf8)!)
