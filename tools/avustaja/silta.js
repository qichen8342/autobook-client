// window.assistant AutoBookin sisäiselle AI-avustajalle.
// Sama rajapinta kuin Electron-version preload.js:ssä, mutta kutsut kulkevat
// QWebChannelin kautta AiAvustaja-olioon ("silta").
(function () {
  if (window.assistant) return;

  let silta = null;
  const odottajat = [];
  const vastaukset = new Map();
  const kieliKuuntelijat = new Set();
  let seuraavaTunnus = 1;

  function valmis() {
    return new Promise((resolve) => { if (silta) resolve(silta); else odottajat.push(resolve); });
  }

  function yhdista() {
    if (typeof qt === 'undefined' || !qt.webChannelTransport) {
      setTimeout(yhdista, 10);
      return;
    }
    new QWebChannel(qt.webChannelTransport, (kanava) => {
      silta = kanava.objects.silta;
      silta.vastaus.connect((tunnus, tulos) => {
        const ratkaise = vastaukset.get(tunnus);
        if (!ratkaise) return;
        vastaukset.delete(tunnus);
        ratkaise(tulos);
      });
      silta.kieliVaihtui.connect((kieli) => {
        kieliKuuntelijat.forEach((kuuntelija) => { try { kuuntelija(kieli); } catch (_) {} });
      });
      odottajat.splice(0).forEach((resolve) => resolve(silta));
    });
  }
  yhdista();

  // invoke: odottaa vastausta (Promise)
  function kysy(nimi, arg) {
    return valmis().then((s) => new Promise((resolve) => {
      const tunnus = seuraavaTunnus++;
      vastaukset.set(tunnus, resolve);
      s.kutsu(tunnus, nimi, arg === undefined ? null : arg);
    }));
  }

  // send: ei vastausta
  function laheta(nimi, arg) {
    if (silta) silta.kutsu(0, nimi, arg === undefined ? null : arg);
    else valmis().then((s) => s.kutsu(0, nimi, arg === undefined ? null : arg));
  }

  // Electronin -webkit-app-region: drag (paneelin otsikkopalkki) ei toimi
  // Qt:ssa: siirretään ikkuna järjestelmän omalla siirrolla
  function raahausAlue(el) {
    for (let e = el; e && e.nodeType === 1; e = e.parentElement) {
      const alue = getComputedStyle(e).getPropertyValue('-webkit-app-region').trim();
      if (alue === 'no-drag') return false;
      if (alue === 'drag') return true;
      if (e.matches('button, input, textarea, select, a')) return false;
    }
    return false;
  }
  window.addEventListener('mousedown', (event) => {
    if (event.button !== 0 || !raahausAlue(event.target)) return;
    event.preventDefault();
    laheta('moveWindow');
  }, true);

  window.assistant = {
    toggle: () => laheta('toggle'),
    hide: () => laheta('hide'),
    quit: () => laheta('quit'),
    dragStart: (offset) => laheta('dragStart', offset),
    dragMove: (point) => laheta('dragMove', point),
    dragEnd: () => laheta('dragEnd'),
    captureWindow: () => kysy('capture'),
    getToken: () => kysy('getToken'),
    getUser: () => kysy('getUser'),
    getLanguage: () => kysy('getLanguage'),
    getCredits: () => kysy('getCredits'),
    onLanguageChange: (callback) => {
      kieliKuuntelijat.add(callback);
      return () => kieliKuuntelijat.delete(callback);
    },
    ask: (payload) => kysy('ask', payload),
    validateToken: () => kysy('validateToken'),
    getFileLimit: () => kysy('getFileLimit'),
    downloadFile: (desc) => kysy('downloadFile', desc),
    listConversations: () => kysy('listConversations'),
    openConversation: (id) => kysy('openConversation', id),
    deleteConversation: (id) => kysy('deleteConversation', id),
    newConversation: () => kysy('newConversation'),
    // Ohjeet ensin: maksuton haku, vastaus pelkistä ohjeista, ohjeikkuna
    searchDocs: (q) => kysy('searchDocs', q),
    docsAnswer: (payload) => kysy('docsAnswer', payload),
    openHelp: (desc) => kysy('openHelp', desc),
    // Ohjeaiheet-välilehti: nykyisen näkymän ohjesivu
    getPage: () => kysy('getPage'),
    // Ohjesivun osoite paneelin sisäistä näyttöä varten
    helpUrl: (desc) => kysy('helpUrl', desc)
  };
})();
