import Foundation

// Keep calls to both Foundation functions across the dynamic library boundary.
@inline(never)
@_optimize(none)
func hasDigit(_ value: Unicode.Scalar) -> Bool {
    CharacterSet.decimalDigits.contains(value)
}

if hasDigit("7") && !hasDigit("X") {
    print("XB11_DIGITS_OK")
}
