import ActivityKit
import Foundation

/// Keeps the Dynamic Island and the Lock Screen up to date while Orbit is connected.
/// iOS lets an app start this only while it is open. After that it can be changed in the background, for up to eight hours.
/// Used on the main thread only, like `Link`.
final class Island {
    private var activity: Activity<OrbitActivity>?, shown: OrbitActivity.ContentState?, shownAt = Date.distantPast, closedByUser = false, watcher: Task<Void, Never>?
    private var wanted: Bool { UserDefaults.standard.object(forKey: "island") as? Bool ?? true }

    /// After iOS has restarted the app, the old one goes on.
    init() { activity = Activity<OrbitActivity>.activities.first; if let activity { follow(activity) } }
    var isUp: Bool { activity != nil }

    func show(_ now: OrbitActivity.ContentState, appIsOpen: Bool) {
        guard wanted, !closedByUser else { if !wanted { end() }; return }
        if let activity, activity.activityState == .active || activity.activityState == .stale {
            if now != shown || shownAt.timeIntervalSinceNow < -60 { shown = now; shownAt = .now; let c = content(now); Task { await activity.update(c) } }
            return
        }
        guard appIsOpen, now.linked, ActivityAuthorizationInfo().areActivitiesEnabled, let new = try? Activity.request(attributes: OrbitActivity(), content: content(now)) else { return }
        activity = new; shown = now; shownAt = .now; follow(new)
    }
    /// Without news for three minutes the app is gone, for example swiped away. Then the old numbers must not stay.
    private func content(_ now: OrbitActivity.ContentState) -> ActivityContent<OrbitActivity.ContentState> { .init(state: now, staleDate: .now.addingTimeInterval(180)) }
    private func follow(_ a: Activity<OrbitActivity>) {
        watcher?.cancel()
        watcher = Task { @MainActor [weak self] in for await s in a.activityStateUpdates where s == .dismissed { if self?.activity?.id == a.id { self?.closedByUser = true; self?.activity = nil } } }
    }
    /// Swiped away stays away until the next connection.
    func fresh() { closedByUser = false }
    func end() { watcher?.cancel(); watcher = nil; shown = nil; guard let old = activity else { return }; activity = nil; Task { await old.end(nil, dismissalPolicy: .immediate) } }
}
