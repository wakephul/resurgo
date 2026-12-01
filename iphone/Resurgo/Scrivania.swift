// il desktop sul monitor: resurgo in modalita' "solo internet". il browser e' quello di ios (WebKit di
// sistema, col suo JIT: va veloce), la nuova scheda fa da desktop con le app web, sotto una striscia con
// la r e l'orologio. il monitor non e' toccabile: tutto arriva dal trackpad del telefono, con un
// puntatore disegnato qui sopra
import UIKit
import WebKit

final class Scrivania: UIViewController, WKNavigationDelegate {
	let web: WKWebView = {
		let c = WKWebViewConfiguration()
		// sul monitor i siti nella versione da computer, non quella da telefono
		c.defaultWebpagePreferences.preferredContentMode = .desktop
		return WKWebView(frame: .zero, configuration: c)
	}()
	private let barra = UIView(), indirizzo = UILabel(), indietro = UILabel(), striscia = UIView()
	private let erre = UILabel(), orologio = UILabel()
	private let puntatore = Puntatore(frame: CGRect(x: 0, y: 0, width: 18, height: 26))
	/// dove sta la punta del puntatore, nelle coordinate della scrivania
	private(set) var punta = CGPoint(x: 200, y: 200)
	/// si sta scrivendo un indirizzo (clic sulla barra dell'indirizzo) invece che nella pagina
	private(set) var scriviIndirizzo = false
	private var testoIndirizzo = ""

	static let grigio = UIColor(red: 0xF3 / 255, green: 0xF3 / 255, blue: 0xF3 / 255, alpha: 1)
	static let linea = UIColor(red: 0xDC / 255, green: 0xDC / 255, blue: 0xDC / 255, alpha: 1)
	static let rosso = UIColor(red: 0xC4 / 255, green: 0x31 / 255, blue: 0x1B / 255, alpha: 1)
	static let cenere = UIColor(red: 0x5E / 255, green: 0x5E / 255, blue: 0x5E / 255, alpha: 1)

	override func viewDidLoad() {
		super.viewDidLoad()
		view.backgroundColor = .white
		barra.backgroundColor = Self.grigio
		indietro.text = "‹"
		indietro.font = .systemFont(ofSize: 26)
		indietro.textColor = Self.cenere
		indirizzo.font = .systemFont(ofSize: 15)
		indirizzo.textColor = Self.cenere
		indirizzo.backgroundColor = .white
		indirizzo.layer.cornerRadius = 8
		indirizzo.layer.borderWidth = 1
		indirizzo.layer.borderColor = Self.linea.cgColor
		indirizzo.clipsToBounds = true
		striscia.backgroundColor = Self.grigio
		erre.text = "r"
		erre.font = .systemFont(ofSize: 22, weight: .medium)
		erre.textColor = Self.rosso
		orologio.font = .monospacedDigitSystemFont(ofSize: 14, weight: .regular)
		orologio.textColor = .black
		web.navigationDelegate = self
		for v in [barra, web, striscia] as [UIView] { view.addSubview(v) }
		for v in [indietro, indirizzo] { barra.addSubview(v) }
		for v in [erre, orologio] { striscia.addSubview(v) }
		view.addSubview(puntatore)
		puntatore.isUserInteractionEnabled = false
		Timer.scheduledTimer(withTimeInterval: 15, repeats: true) { [weak self] _ in self?.ora() }
		ora()
		casa()
	}

	override func viewDidLayoutSubviews() {
		super.viewDidLayoutSubviews()
		let b = view.bounds, alta: CGFloat = 52, bassa: CGFloat = 40
		barra.frame = CGRect(x: 0, y: 0, width: b.width, height: alta)
		indietro.frame = CGRect(x: 16, y: 8, width: 30, height: 36)
		indirizzo.frame = CGRect(x: 56, y: 9, width: b.width - 72, height: 34)
		striscia.frame = CGRect(x: 0, y: b.height - bassa, width: b.width, height: bassa)
		erre.frame = CGRect(x: 18, y: 4, width: 30, height: 32)
		orologio.frame = CGRect(x: b.width - 90, y: 4, width: 74, height: 32)
		orologio.textAlignment = .right
		web.frame = CGRect(x: 0, y: alta, width: b.width, height: b.height - alta - bassa)
		punta = CGPoint(x: min(max(punta.x, 0), b.width - 1), y: min(max(punta.y, 0), b.height - 1))
		puntatore.frame.origin = punta
		mostraIndirizzo()
	}

	private func ora() {
		let f = DateFormatter()
		f.dateFormat = "HH:mm"
		orologio.text = f.string(from: Date())
	}

	private func mostraIndirizzo() {
		let testo = scriviIndirizzo ? testoIndirizzo + "|" : (web.url?.absoluteString.hasPrefix("about:") == false ? web.url?.absoluteString ?? "" : "")
		indirizzo.text = "   " + (testo.isEmpty && !scriviIndirizzo ? "Cerca o scrivi un indirizzo" : testo)
		indirizzo.layer.borderColor = (scriviIndirizzo ? Self.rosso : Self.linea).cgColor
		indirizzo.layer.borderWidth = scriviIndirizzo ? 2 : 1
	}

	func webView(_ w: WKWebView, didCommit n: WKNavigation!) { mostraIndirizzo() }
	func webView(_ w: WKWebView, didFinish n: WKNavigation!) { mostraIndirizzo() }

	// MARK: quello che arriva dal telefono

	func muovi(_ dx: CGFloat, _ dy: CGFloat) {
		let b = view.bounds
		punta = CGPoint(x: min(max(punta.x + dx, 0), b.width - 1), y: min(max(punta.y + dy, 0), b.height - 1))
		puntatore.frame.origin = punta
	}

	/// il clic; `scrittura` dice se dopo il clic si scrive da qualche parte (un campo della pagina o
	/// l'indirizzo), cosi' il telefono apre o chiude la sua tastiera
	func clic(scrittura: @escaping (Bool) -> Void) {
		if barra.frame.contains(punta) {
			if punta.x < indirizzo.frame.minX { esciIndirizzo(); web.goBack(); scrittura(false); return }
			scriviIndirizzo = true
			testoIndirizzo = ""
			mostraIndirizzo()
			scrittura(true)
			return
		}
		esciIndirizzo()
		if striscia.frame.contains(punta) {
			if punta.x < 60 { casa() }
			scrittura(false)
			return
		}
		guard web.frame.contains(punta) else { scrittura(false); return }
		// il clic nella pagina: nelle coordinate css della pagina, sull'elemento sotto la punta
		let p = CGPoint(x: punta.x - web.frame.minX, y: punta.y - web.frame.minY)
		web.callAsyncJavaScript("""
			const s = window.innerWidth / larghezza, x = px * s, y = py * s;
			const e = document.elementFromPoint(x, y);
			if (!e) return;
			const o = {bubbles: true, cancelable: true, composed: true, clientX: x, clientY: y, view: window, button: 0};
			e.dispatchEvent(new PointerEvent('pointerdown', o));
			e.dispatchEvent(new MouseEvent('mousedown', o));
			if (e.focus) e.focus();
			e.dispatchEvent(new PointerEvent('pointerup', o));
			e.dispatchEvent(new MouseEvent('mouseup', o));
			e.click();
			const a = document.activeElement;
			return !!a && (a.isContentEditable || ['INPUT', 'TEXTAREA', 'SELECT'].includes(a.tagName));
			""", arguments: ["px": p.x, "py": p.y, "larghezza": web.bounds.width], in: nil, in: .page) { r in
			if case .success(let v) = r { scrittura((v as? Bool) == true) } else { scrittura(false) }
		}
	}

	func scorri(_ dx: CGFloat, _ dy: CGFloat) {
		let s = web.scrollView
		let massimo = CGPoint(x: max(0, s.contentSize.width - s.bounds.width), y: max(0, s.contentSize.height - s.bounds.height + s.adjustedContentInset.bottom))
		s.contentOffset = CGPoint(x: min(max(s.contentOffset.x + dx, 0), massimo.x), y: min(max(s.contentOffset.y + dy, 0), massimo.y))
	}

	func scrivi(_ t: String) {
		if scriviIndirizzo { testoIndirizzo += t; mostraIndirizzo(); return }
		web.callAsyncJavaScript("""
			const e = document.activeElement;
			if (!e) return;
			if (!document.execCommand('insertText', false, t) && 'value' in e) {
				e.value += t;
				e.dispatchEvent(new Event('input', {bubbles: true}));
			}
			""", arguments: ["t": t], in: nil, in: .page) { _ in }
	}

	func cancella() {
		if scriviIndirizzo { if !testoIndirizzo.isEmpty { testoIndirizzo.removeLast() }; mostraIndirizzo(); return }
		web.evaluateJavaScript("document.execCommand('delete')")
	}

	func invio() {
		if scriviIndirizzo {
			let t = testoIndirizzo.trimmingCharacters(in: .whitespaces)
			esciIndirizzo()
			if !t.isEmpty { apri(t) }
			return
		}
		web.evaluateJavaScript("""
			(function () {
				const e = document.activeElement;
				if (!e) return;
				const o = {key: 'Enter', code: 'Enter', keyCode: 13, which: 13, bubbles: true, cancelable: true};
				const giu = e.dispatchEvent(new KeyboardEvent('keydown', o));
				e.dispatchEvent(new KeyboardEvent('keyup', o));
				if (giu && e.form && e.tagName === 'INPUT') e.form.requestSubmit ? e.form.requestSubmit() : e.form.submit();
			})()
			""")
	}

	func indietroNellaStoria() { esciIndirizzo(); web.goBack() }

	private func esciIndirizzo() { if scriviIndirizzo { scriviIndirizzo = false; mostraIndirizzo() } }

	/// un indirizzo se sembra un indirizzo, altrimenti una ricerca
	func apri(_ t: String) {
		var u = t
		if !t.contains(" ") && t.contains(".") {
			if !t.contains("://") { u = "https://" + t }
		} else {
			// mwmbl: open source, senza scopo di lucro, indice suo (come favilla sui computer senza searxng)
			var c = URLComponents(string: "https://mwmbl.org/search")!
			c.queryItems = [URLQueryItem(name: "q", value: t)]
			u = c.url!.absoluteString
		}
		if let url = URL(string: u) { web.load(URLRequest(url: url)) }
	}

	/// la nuova scheda: le app web, cioe' siti che si aprono come programmi
	func casa() {
		esciIndirizzo()
		let app = [("Wikipedia", "https://it.wikipedia.org", "#F1EFE8", "#444441"),
			("Mappe", "https://www.openstreetmap.org", "#EAF3DE", "#27500A"),
			("Documenti", "https://cryptpad.fr", "#E6F1FB", "#0C447C"),
			("Libri", "https://www.liberliber.it", "#FCEBEB", "#A32D2D"),
			("Dizionario", "https://it.wiktionary.org", "#F1EFE8", "#444441"),
			("Meteo", "https://www.ilmeteo.it", "#E6F1FB", "#0C447C")]
		let icone = app.map { n, u, f, t in
			"<a href=\"\(u)\"><span style=\"background:\(f);color:\(t)\">\(n.prefix(1))</span>\(n)</a>"
		}.joined()
		web.loadHTMLString("""
			<!doctype html><meta name=viewport content="width=device-width">
			<style>
			body{font-family:-apple-system,sans-serif;margin:0;display:flex;justify-content:center}
			div{display:grid;grid-template-columns:repeat(6,110px);gap:28px;margin-top:18vh}
			a{color:#141414;text-decoration:none;font-size:15px;text-align:center}
			span{display:flex;width:64px;height:64px;border-radius:32px;margin:0 auto 10px;align-items:center;justify-content:center;font-size:26px}
			</style><div>\(icone)</div>
			""", baseURL: nil)
	}
}

/// la freccia del puntatore, nera col bordo bianco
final class Puntatore: UIView {
	override init(frame: CGRect) { super.init(frame: frame); backgroundColor = .clear }
	required init?(coder: NSCoder) { fatalError() }
	override func draw(_ r: CGRect) {
		let p = UIBezierPath()
		p.move(to: CGPoint(x: 1, y: 1))
		p.addLine(to: CGPoint(x: 1, y: 21))
		p.addLine(to: CGPoint(x: 6, y: 16))
		p.addLine(to: CGPoint(x: 10, y: 24))
		p.addLine(to: CGPoint(x: 13, y: 23))
		p.addLine(to: CGPoint(x: 9, y: 15))
		p.addLine(to: CGPoint(x: 16, y: 15))
		p.close()
		UIColor.black.setFill()
		p.fill()
		UIColor.white.setStroke()
		p.lineWidth = 1.5
		p.stroke()
	}
}
