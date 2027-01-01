struct XB15Probe {
    let xb15Member: Int
}

@inline(never)
func verify(_ sample: XB15Probe) {
    let observed = sample.xb15Member
    if observed == 42 {
        print("XB15_SWIFT_OK")
    }
}

verify(XB15Probe(xb15Member: 42))
