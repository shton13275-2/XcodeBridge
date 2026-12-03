import Foundation

struct ProbePayload: Decodable {
    let value: Int
}

func require(_ condition: @autoclosure () -> Bool, _ message: String) throws {
    if !condition() {
        throw NSError(
            domain: "XcodeBridgeSwiftProbe",
            code: 1,
            userInfo: [NSLocalizedDescriptionKey: message]
        )
    }
}

let url = URL(string: "https://example.com/xcodebridge")
try require(url?.host == "example.com", "URL parsing")

let bytes = Data("{\"value\":42}".utf8)
let payload = try JSONDecoder().decode(ProbePayload.self, from: bytes)
try require(payload.value == 42, "JSONDecoder")

let locale = Locale(identifier: "en_US")
try require(!locale.identifier.isEmpty, "Locale")

var calendar = Calendar(identifier: .gregorian)
calendar.timeZone = TimeZone(secondsFromGMT: 0)!
let components = calendar.dateComponents([.year], from: Date(timeIntervalSince1970: 0))
try require(components.year == 1970, "Calendar")

print("SWIFT_FOUNDATION_PROBE_OK")
print("URL.host=\(url!.host!) JSON.value=\(payload.value) Locale.id=\(locale.identifier) Calendar.year=\(components.year!)")
