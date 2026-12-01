// le password di favilla, dalla parte della pagina. gira in un mondo javascript separato ("favilla"): la pagina
// non vede queste funzioni ne' il canale verso favilla, vede solo i campi del modulo (come in ogni browser).
// solo nella pagina principale (non nei riquadri), solo in https o sul computer stesso.
// a favilla manda: {tipo: "modulo"} quando la persona clicca (o arriva con Tab) nel campo password o nel nome
// prima di lui, {tipo: "invio", utente, password} quando manda il modulo. favilla riempie chiamando favillaRiempi,
// solo il campo scelto dalla persona: un modulo che la persona non vede (minuscolo, trasparente, coperto) non lo
// tocca nessuno, perche' nessuno ci clicca.
(() => {
	const locale = ['localhost', '127.0.0.1', '[::1]'].includes(location.hostname);
	if (window.top !== window || !(location.protocol === 'https:' || (location.protocol === 'http:' && locale))) return;
	const manda = m => window.webkit.messageHandlers.favilla.postMessage(Object.assign({origine: location.origin}, m));
	// mai i campi nascosti: quelli che la persona non vede non si riempiono e non si leggono
	const visibile = e => {
		const r = e.getBoundingClientRect(), s = getComputedStyle(e);
		// anche quelli spostati fuori dalla pagina o grandi un punto
		return e.type !== 'hidden' && !e.disabled && r.width > 2 && r.height > 2 && r.right + scrollX > 0 &&
			r.bottom + scrollY > 0 && s.visibility !== 'hidden' && s.opacity !== '0';
	};
	const password = () => [...document.querySelectorAll('input[type=password]')].filter(visibile);
	// il nome utente: l'ultimo campo di testo visibile prima della password, nello stesso modulo
	const utente = p => {
		let u = null;
		for (const e of (p.form || document).querySelectorAll('input'))
			if (/^(text|email|tel)$/.test(e.type) && visibile(e) && (e.compareDocumentPosition(p) & Node.DOCUMENT_POSITION_FOLLOWING)) u = e;
		return u;
	};
	const metti = (e, v) => {
		e.value = v;
		e.dispatchEvent(new Event('input', {bubbles: true}));
		e.dispatchEvent(new Event('change', {bubbles: true}));
	};

	// solo con un gesto vero della persona (la pagina non li puo' fare): clic nel campo, o Tab che ci arriva
	let detto = false, scelto = null;
	const tocca = ev => {
		const e = ev.target;
		if (!ev.isTrusted || !(e instanceof HTMLInputElement) || !visibile(e)) return;
		const p = e.type === 'password' ? e : password().find(q => utente(q) === e);
		if (!p) return;
		scelto = p;
		if (!detto) { detto = true; manda({tipo: 'modulo'}); }
	};
	document.addEventListener('mousedown', tocca, true);
	document.addEventListener('keyup', ev => { if (ev.key === 'Tab') tocca(ev); }, true);

	// solo quando la persona manda il modulo davvero (eventi veri, non fatti dalla pagina)
	const invio = ev => {
		if (!ev.isTrusted) return;
		const p = password().filter(e => e.value).pop(); // con due campi (password nuova e ripetuta) l'ultimo
		if (!p) return;
		const u = utente(p);
		manda({tipo: 'invio', utente: u ? u.value : '', password: p.value});
	};
	document.addEventListener('submit', invio, true);
	document.addEventListener('keydown', ev => { if (ev.key === 'Enter' && ev.target.type === 'password') invio(ev); }, true);
	document.addEventListener('click', ev => {
		const b = ev.target.closest && ev.target.closest('button, input[type=submit]');
		if (b && b.form && b.form.querySelector('input[type=password]')) invio(ev);
	}, true);

	// chiamata da favilla. riempie solo se la pagina e' ancora quella dell'origine giusta, solo il campo scelto
	// dalla persona, e solo se e' ancora visibile e vuoto
	window.favillaRiempi = (origine, nome, segreto) => {
		if (location.origin !== origine) return false;
		const p = scelto;
		if (!p || !p.isConnected || !visibile(p) || p.value) return false;
		const u = utente(p);
		if (u && nome && !u.value) metti(u, nome);
		metti(p, segreto);
		return true;
	};
})();
