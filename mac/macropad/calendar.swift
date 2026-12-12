// Prints the next calendar event (today or tomorrow) as JSON, for Khari's "Next meeting"
// widget: {"title", "start", "end" (UTC seconds), "url"} or {} when there is none, or
// {"error"} when calendar access isn't granted.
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

let now = Date()
let end = Calendar.current.date(byAdding: .day, value: 2, to: Calendar.current.startOfDay(for: now))!
let events = store.events(matching: store.predicateForEvents(withStart: now, end: end, calendars: nil))
  .filter { !$0.isAllDay && $0.endDate > now && $0.status != .canceled }
  .sorted { $0.startDate < $1.startDate }

guard let e = events.first else { out([:]); exit(0) }

// A video link from the URL, location or notes (Zoom, Meet, Teams, Webex).
let text = [e.url?.absoluteString, e.location, e.notes].compactMap { $0 }.joined(separator: " ")
let pattern = #"https://[^\s<>"]*(zoom\.us|meet\.google\.com|teams\.microsoft\.com|teams\.live\.com|webex\.com)[^\s<>"]*"#
var link = ""
if let r = text.range(of: pattern, options: .regularExpression) { link = String(text[r]) }

out(["title": e.title ?? "Event", "start": Int(e.startDate.timeIntervalSince1970),
     "end": Int(e.endDate.timeIntervalSince1970), "url": link])
