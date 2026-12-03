@inline(never)
@_cdecl("xb5_cc_integer_pair")
public func xb5_cc_integer_pair(_ lhs: Int64, _ rhs: Int64) -> Int64 {
    lhs &+ rhs
}

@inline(never)
@_cdecl("xb5_cc_mixed_fp")
public func xb5_cc_mixed_fp(_ integer: Int64, _ single: Float, _ decimal: Double) -> Double {
    Double(integer) + Double(single) + decimal
}

@inline(never)
@_cdecl("xb5_cc_six_integer")
public func xb5_cc_six_integer(_ a: Int64, _ b: Int64, _ c: Int64, _ d: Int64, _ e: Int64, _ f: Int64) -> Int64 {
    a &+ b &+ c &+ d &+ e &+ f
}

@inline(never)
public func xb5_native_swift_integer_pair(_ lhs: Int64, _ rhs: Int64) -> Int64 {
    lhs &+ rhs
}

@inline(never)
public func xb5_native_swift_mixed_fp(_ integer: Int64, _ single: Float, _ decimal: Double) -> Double {
    Double(integer) + Double(single) + decimal
}

@inline(never)
public func xb5_native_swift_six_integer(_ a: Int64, _ b: Int64, _ c: Int64, _ d: Int64, _ e: Int64, _ f: Int64) -> Int64 {
    a &+ b &+ c &+ d &+ e &+ f
}
