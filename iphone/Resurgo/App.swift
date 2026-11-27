// resurgo per iphone: il telefono fa da trackpad e tastiera, il desktop sta sul monitor esterno.
// senza monitor il desktop si vede in piccolo sopra il trackpad (anteprima), per provarlo.
import UIKit

@main
final class AppDelegate: UIResponder, UIApplicationDelegate {
	func application(_ application: UIApplication, configurationForConnecting sessione: UISceneSession,
		options: UIScene.ConnectionOptions) -> UISceneConfiguration {
		let c = UISceneConfiguration(name: nil, sessionRole: sessione.role)
		c.delegateClass = sessione.role == .windowExternalDisplayNonInteractive ? MonitorScena.self : TelefonoScena.self
		return c
	}
}

/// tiene l'unica scrivania e sa dove sta: sul monitor esterno o in anteprima sul telefono
final class Coordinatore {
	static let tutto = Coordinatore()
	let scrivania = Scrivania()
	weak var telefono: Trackpad?
	var monitor: UIWindow?

	func monitorCollegato(_ finestra: UIWindow) {
		scrivania.view.removeFromSuperview()
		scrivania.removeFromParent()
		scrivania.view.transform = .identity
		monitor = finestra
		finestra.rootViewController = scrivania
		finestra.isHidden = false
		telefono?.aggiorna()
	}

	func monitorStaccato() {
		monitor?.rootViewController = nil
		monitor = nil
		telefono?.aggiorna()
	}
}

final class TelefonoScena: UIResponder, UIWindowSceneDelegate {
	var window: UIWindow?
	func scene(_ scena: UIScene, willConnectTo sessione: UISceneSession, options: UIScene.ConnectionOptions) {
		guard let s = scena as? UIWindowScene else { return }
		let w = UIWindow(windowScene: s)
		let t = Trackpad()
		Coordinatore.tutto.telefono = t
		w.rootViewController = t
		w.makeKeyAndVisible()
		window = w
	}
}

final class MonitorScena: UIResponder, UIWindowSceneDelegate {
	var window: UIWindow?
	func scene(_ scena: UIScene, willConnectTo sessione: UISceneSession, options: UIScene.ConnectionOptions) {
		guard let s = scena as? UIWindowScene else { return }
		let w = UIWindow(windowScene: s)
		window = w
		Coordinatore.tutto.monitorCollegato(w)
	}
	func sceneDidDisconnect(_ scena: UIScene) {
		window = nil
		Coordinatore.tutto.monitorStaccato()
	}
}
