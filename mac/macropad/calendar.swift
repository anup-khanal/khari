// Prints today's and tomorrow's timed calendar events as JSON, for Khari's meeting
// widgets: {"events": [{"title", "start", "end" (UTC seconds), "url", "location",
// "calendar"}], "sources": [account names]}, or {"error"} without calendar access.
import EventKit
import Foundation

let store = EKEventStore()
let done = DispatchSemaphore(value: 0)
var granted = false
if #available(macOS 14.0, *) {
  store.requestFullAccessToEvents { ok, _ in granted = ok; done.signal() }
} else {
  store.requestAccess(to: .event) { ok, _ in granted = ok; done.signal() }
}
done.wait()

func out(_ obj: [String: Any]) {
  let data = try! JSONSerialization.data(withJSONObject: obj)
  print(String(data: data, encoding: .utf8)!)
}

guard granted else { out(["error": "no calendar access"]); exit(0) }

let cal = Calendar.current
let dayStart = cal.startOfDay(for: Date())
let end = cal.date(byAdding: .day, value: 2, to: dayStart)!
let events = store.events(matching: store.predicateForEvents(withStart: dayStart, end: end, calendars: nil))
  .filter { !$0.isAllDay && $0.status != .canceled }
  .sorted { $0.startDate < $1.startDate }

// A video link from the URL, location or notes (Teams, Zoom, Meet, Webex).
let pattern = #"https://[^\s<>"]*(teams\.microsoft\.com|teams\.live\.com|zoom\.us|meet\.google\.com|webex\.com)[^\s<>"]*"#
func link(_ e: EKEvent) -> String {
  let text = [e.url?.absoluteString, e.location, e.notes].compactMap { $0 }.joined(separator: " ")
  if let r = text.range(of: pattern, options: .regularExpression) { return String(text[r]) }
  return ""
}

let list: [[String: Any]] = events.map { e in
  var location = e.location ?? ""
  if location.hasPrefix("https://") || location.contains("Microsoft Teams") { location = "" }
  return ["title": e.title ?? "Event", "start": Int(e.startDate.timeIntervalSince1970),
          "end": Int(e.endDate.timeIntervalSince1970), "url": link(e), "location": location,
          "calendar": e.calendar.title]
}
let sources = Array(Set(store.calendars(for: .event).map { $0.source.title })).sorted()
out(["events": list, "sources": sources])
