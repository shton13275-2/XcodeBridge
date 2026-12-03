@frozen
public struct XB5ABIRecord {
    public var signedValue: Int64
    public var enabled: Bool
    public init(signedValue: Int64, enabled: Bool) {
        self.signedValue = signedValue
        self.enabled = enabled
    }
}
public func xb5_abi_swift_add_one(_ value: Int64) -> Int64 { value &+ 1 }
@_cdecl("xb5_abi_c_add_one")
public func xb5_abi_c_add_one(_ value: Int64) -> Int64 { value &+ 1 }
