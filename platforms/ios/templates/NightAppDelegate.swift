import UIKit

@main
final class NightGeneratedAppDelegate: UIResponder, UIApplicationDelegate {
    var window: UIWindow?

    func application(_ application: UIApplication,
                     didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]? = nil) -> Bool {
        let applicationWindow = UIWindow(frame: UIScreen.main.bounds)
        applicationWindow.rootViewController = NightIOSHostController(game: MainGame())
        applicationWindow.makeKeyAndVisible()
        window = applicationWindow
        return true
    }
}
