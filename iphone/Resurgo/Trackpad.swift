// lo schermo del telefono: un trackpad. un dito muove il puntatore, un tocco clicca, due dita scorrono.
// sotto, indietro, tastiera e home. una tastiera bluetooth scrive direttamente
import UIKit

final class Trackpad: UIViewController, UITextFieldDelegate {
	private let stato = UILabel(), piano = UIView(), anteprima = UIView()
	private let campo = CampoNascosto()
	private var pulsanti: [UIButton] = []
	private var ultimo = CGPoint.zero, ultimoScorri = CGPoint.zero

	private var scrivania: Scrivania { Coordinatore.tutto.scrivania }
	private var conMonitor: Bool { Coordinatore.tutto.monitor != nil }

	override func viewDidLoad() {
		super.viewDidLoad()
		view.backgroundColor = Scrivania.grigio
		stato.font = .systemFont(ofSize: 14)
		stato.textColor = Scrivania.cenere
		stato.numberOfLines = 0
		piano.backgroundColor = .white
		piano.layer.cornerRadius = 16
		piano.layer.borderWidth = 1
		piano.layer.borderColor = Scrivania.linea.cgColor
		anteprima.clipsToBounds = true
		anteprima.layer.borderWidth = 1
		anteprima.layer.borderColor = Scrivania.linea.cgColor
		for v in [stato, anteprima, piano] { view.addSubview(v) }

		for (titolo, azione) in [("Indietro", #selector(indietro)), ("Tastiera", #selector(tastiera)), ("Home", #selector(home))] {
			var c = UIButton.Configuration.plain()
			c.title = titolo
			c.baseForegroundColor = .black
			let b = UIButton(configuration: c)
			b.backgroundColor = .white
			b.layer.cornerRadius = 10
			b.layer.borderWidth = 1
			b.layer.borderColor = Scrivania.linea.cgColor
			b.addTarget(self, action: azione, for: .touchUpInside)
			view.addSubview(b)
			pulsanti.append(b)
		}

		// il campo nascosto riceve la tastiera del telefono (e quella bluetooth quando e' attivo)
		campo.delegate = self
		campo.autocorrectionType = .no
		campo.autocapitalizationType = .none
		campo.spellCheckingType = .no
		campo.alpha = 0.01
		campo.indietro = { [weak self] in self?.scrivania.cancella() }
		view.addSubview(campo)

		let muovi = UIPanGestureRecognizer(target: self, action: #selector(muovi(_:)))
		muovi.maximumNumberOfTouches = 1
		let scorri = UIPanGestureRecognizer(target: self, action: #selector(scorri(_:)))
		scorri.minimumNumberOfTouches = 2
		let tocco = UITapGestureRecognizer(target: self, action: #selector(clic))
		for g in [muovi, scorri, tocco] as [UIGestureRecognizer] { piano.addGestureRecognizer(g) }
		aggiorna()
	}

	override func viewDidLayoutSubviews() {
		super.viewDidLayoutSubviews()
		let s = view.safeAreaLayoutGuide.layoutFrame, m: CGFloat = 16
		stato.frame = CGRect(x: s.minX + m, y: s.minY + 8, width: s.width - 2 * m, height: 40)
		var su = stato.frame.maxY + 8
		if conMonitor {
			anteprima.frame = .zero
		} else {
			// senza monitor la scrivania si vede qui, rimpicciolita: 1280x800 come un portatile
			let l = s.width - 2 * m, scala = l / 1280
			anteprima.frame = CGRect(x: s.minX + m, y: su, width: l, height: 800 * scala)
			let d = scrivania.view!
			d.transform = .identity
			d.frame = CGRect(x: 0, y: 0, width: 1280, height: 800)
			d.transform = CGAffineTransform(scaleX: scala, y: scala)
			d.frame.origin = .zero
			su = anteprima.frame.maxY + 12
		}
		let hPulsanti: CGFloat = 50, giu = s.maxY - hPulsanti - 8
		piano.frame = CGRect(x: s.minX + m, y: su, width: s.width - 2 * m, height: giu - su - 12)
		let lp = (s.width - 2 * m - 16) / 3
		for (i, b) in pulsanti.enumerated() {
			b.frame = CGRect(x: s.minX + m + CGFloat(i) * (lp + 8), y: giu, width: lp, height: hPulsanti)
		}
	}

	/// il monitor si e' collegato o staccato
	func aggiorna() {
		if conMonitor {
			stato.text = "Monitor collegato. Un dito muove il puntatore, un tocco clicca, due dita scorrono."
		} else {
			stato.text = "Nessun monitor: la scrivania si vede qui sopra. Collega un monitor per usarla in grande."
			if scrivania.parent !== self {
				addChild(scrivania)
				anteprima.addSubview(scrivania.view)
				scrivania.didMove(toParent: self)
			}
		}
		view.setNeedsLayout()
	}

	// MARK: gesti

	@objc private func muovi(_ g: UIPanGestureRecognizer) {
		let p = g.translation(in: piano)
		if g.state == .began { ultimo = .zero }
		var dx = p.x - ultimo.x, dy = p.y - ultimo.y
		ultimo = p
		// accelerazione: piano si va preciso, veloce si attraversa lo schermo
		let v = hypot(dx, dy), k: CGFloat = v > 12 ? 3.2 : (v > 4 ? 2.2 : 1.4)
		dx *= k; dy *= k
		scrivania.muovi(dx, dy)
	}

	@objc private func scorri(_ g: UIPanGestureRecognizer) {
		let p = g.translation(in: piano)
		if g.state == .began { ultimoScorri = .zero }
		// come sul trackpad del mac: le dita spingono la pagina
		scrivania.scorri(-(p.x - ultimoScorri.x) * 2, -(p.y - ultimoScorri.y) * 2)
		ultimoScorri = p
	}

	@objc private func clic() {
		// la tastiera del telefono si apre da sola su un campo di testo e si chiude altrove. con una
		// tastiera bluetooth quella del telefono non compare, ma i tasti arrivano lo stesso al campo
		scrivania.clic { [weak self] scrive in
			guard let self else { return }
			if scrive { if !self.campo.isFirstResponder { self.campo.becomeFirstResponder() } }
			else if self.campo.isFirstResponder { self.campo.resignFirstResponder(); self.becomeFirstResponder() }
		}
	}

	@objc private func indietro() { scrivania.indietroNellaStoria() }
	@objc private func home() { scrivania.casa() }
	@objc private func tastiera() {
		if campo.isFirstResponder { campo.resignFirstResponder() } else { campo.becomeFirstResponder() }
	}

	// MARK: tastiera: ogni carattere va alla pagina (o all'indirizzo), il campo resta vuoto

	func textField(_ t: UITextField, shouldChangeCharactersIn r: NSRange, replacementString s: String) -> Bool {
		if s.isEmpty { scrivania.cancella() } else { scrivania.scrivi(s) }
		return false
	}

	func textFieldShouldReturn(_ t: UITextField) -> Bool {
		scrivania.invio()
		return false
	}

	// una tastiera bluetooth senza il campo attivo: i tasti arrivano qui
	override var canBecomeFirstResponder: Bool { true }
	override func viewDidAppear(_ animated: Bool) { super.viewDidAppear(animated); becomeFirstResponder() }
	override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
		var gestito = false
		for p in presses {
			guard let k = p.key else { continue }
			gestito = true
			switch k.keyCode {
			case .keyboardDeleteOrBackspace: scrivania.cancella()
			case .keyboardReturnOrEnter: scrivania.invio()
			default:
				if !k.characters.isEmpty && !k.modifierFlags.contains(.command) { scrivania.scrivi(k.characters) } else { gestito = false }
			}
		}
		if !gestito { super.pressesBegan(presses, with: event) }
	}
}

/// un campo di testo che avvisa anche quando si preme cancella col campo vuoto
final class CampoNascosto: UITextField {
	var indietro: (() -> Void)?
	override func deleteBackward() { indietro?() }
}
