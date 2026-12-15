// The phone page of gate-wifi (http://192.168.4.1): channel, batteries, best runs.
#pragma once

static const char kPage[] = R"HTML(<!DOCTYPE html>
<html lang="pl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LabTimer</title>
<style>
 *{box-sizing:border-box}
 body{font-family:sans-serif;max-width:560px;margin:0 auto;padding:12px;background:#111;color:#eee}
 h2{font-size:17px;margin:22px 0 8px}
 button{font-size:18px;padding:12px;border-radius:8px;border:1px solid #555;background:#222;color:#eee;min-height:48px}
 button:focus-visible,input:focus-visible,a:focus-visible,summary:focus-visible{outline:3px solid #fc3}
 #bp{padding:8px 10px;border-radius:8px;background:#632;font-size:14px;margin-bottom:10px}
 #bp.ok{background:#253}
 #ch{display:grid;grid-template-columns:repeat(4,1fr);gap:8px}
 #ch button{font-weight:bold;font-size:20px}
 #ch button[aria-pressed=true]{background:#fc3;color:#111;border-color:#fc3}
 .best{background:#1c1c1c;border-radius:8px;padding:4px 12px}
 .row{display:grid;grid-template-columns:1fr auto;align-items:baseline;padding:9px 0;border-bottom:1px solid #333}
 .row:last-child{border:0}
 .row b{font-size:28px;font-variant-numeric:tabular-nums}
 .row small{grid-column:1/3;color:#aaa;font-size:14px}
 #fast{background:#1c1c1c;border-radius:8px;padding:12px;text-align:center;color:#aaa;font-size:14px}
 #fast b{display:block;font-size:52px;line-height:1.1;color:#6e9;font-variant-numeric:tabular-nums}
 #rank td{font-size:20px}
 #new{width:100%;background:#2a7a4f;border-color:#2a7a4f;font-weight:bold;margin-top:12px}
 .m{color:#aaa;font-size:14px;margin:6px 0}
 table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}
 th{font-size:13px;color:#aaa;font-weight:normal;text-align:right;padding:4px}
 td{padding:8px 4px;border-top:1px solid #333;font-size:17px;text-align:right}
 th:first-child,td:first-child{text-align:left}
 .fast{color:#6e9}
 details{margin-top:24px;border-top:1px solid #333;padding-top:12px}
 form{display:flex;gap:8px;margin:12px 0}
 input{flex:1;min-width:0;font-size:17px;padding:10px;border-radius:8px;border:1px solid #555;background:#222;color:#eee}
 a{color:#9cf;display:inline-block;padding:12px 0}
 #calNow{font-size:40px;font-weight:bold;font-variant-numeric:tabular-nums}
 #bar{position:relative;height:22px;background:#222;border-radius:8px;overflow:hidden;margin:6px 0}
 #fill{height:100%;width:0;background:#47a}
 #fill.over{background:#6e9}
 #mark{position:absolute;top:0;bottom:0;width:3px;background:#fc3}
 #radioBox button{width:100%;margin:6px 0}
 #radioBox select{width:100%}
 #calBox button{width:100%;margin:6px 0}
 #calBox label{display:grid;grid-template-columns:1fr 110px;align-items:center;gap:8px;margin:10px 0}
 #calBox ol{padding-left:22px}
 #calBox li{margin:12px 0}
 #calMsg{min-height:20px;color:#fc3;margin:8px 0}
 .del{font-size:15px;padding:6px 12px;min-height:40px;color:#f99}
 #clear{color:#f99}
 select{font-size:18px;padding:10px;min-height:48px;border-radius:8px;border:1px solid #555;background:#222;color:#eee}
</style></head><body>
<div id="bp">Łączę…</div>
<div id="ch" role="group" aria-label="Kanał"></div>
<button id="new">Nowa bateria</button>
<p class="m" id="hint"></p>

<h2 id="rankT">Ranking</h2>
<div id="fast"></div>
<table id="rank"></table>

<h2 id="curT">Ta bateria</h2>
<div class="best" id="cur"></div>
<p class="m" id="lapMsg" role="status"></p>
<table id="laps"></table>

<h2>Rekordy pod rząd</h2>
<div class="best" id="rec"></div>

<h2>Baterie</h2>
<table id="bats"></table>

<details id="calBox"><summary>Czułość bramki (kalibracja)</summary>
<h2 id="calT"></h2>
<div><span id="calNow">–</span> dB, siła sygnału</div>
<div id="bar"><div id="fill"></div><div id="mark"></div></div>
<p class="m">Żółta kreska to próg. Przelot liczy się, gdy sygnał ją przekroczy.</p>
<ol>
<li>Naciśnij i przez 20 s noś włączonego drona <b>po całym torze, ale nie przez bramkę z czujnikiem</b>. Przejdź też tuż obok niej.
<button data-w="near">Zmierz tor bez bramki</button><span id="near"></span></li>
<li>Naciśnij i w ciągu 20 s przenieś drona <b>przez bramkę</b> raz, środkiem, tak jak latasz.
<button data-w="in">Zmierz w bramce</button><span id="in"></span></li>
<li>Sprawdź próg i zapisz.
<label>Próg (dB), więcej = mniej czuły<input id="enter" type="number" min="2" max="60" step="0.5" inputmode="decimal"></label>
<label>Najkrótsze okrążenie (s)<input id="minlap" type="number" min="1" max="120" step="0.5" inputmode="decimal"></label>
<button id="calSave">Zapisz</button></li>
</ol>
<p id="calMsg" role="status"></p>
<p class="m" id="calState"></p>
<p class="m">Każdy kanał ma własny próg. Przeloty w czasie pomiaru nie liczą się jako okrążenia.</p>
</details>

<details id="radioBox"><summary>Aparatura</summary>
<p class="m">Wybierz raz swoją aparaturę. Bramka przywoła ją wtedy sama, także gdy radio włączysz pierwsze. Cudzych nie rusza.</p>
<p><label>Sieć backpacka<select id="radio"></select></label></p>
<button id="scan">Szukaj aparatur</button>
<p class="m">Szukanie widzi tylko backpack, który ma teraz własną sieć: wyłącz bramkę, włącz radio, odczekaj minutę i włącz bramkę. Dopóki szukasz, strona może na chwilę stracić połączenie.</p>
<p class="m" id="radioMsg" role="status"></p>
</details>

<details><summary>OSD, test i dane</summary>
<p><label>Kanał na OSD pilota z aparaturą: <select id="osd"></select></label></p>
<p class="m">To ustawienie jest wspólne. Kanał na górze strony zmienia tylko widok na tym telefonie.</p>
<form id="f"><input id="t" maxlength="32" placeholder="tekst testowy na OSD" aria-label="Tekst testowy" required><button>Wyślij</button></form>
<p class="m" id="msg"></p>
<p class="m" id="info"></p>
<a href="/laps.csv" download="okrazenia.csv">Pobierz wszystkie czasy (CSV)</a><br>
<button id="clear">Usuń wszystkie czasy</button>
</details>
<script>
// The channel picked on this phone; null: none yet, the board answers with the OSD channel.
let mine = null, fails = 0;
try { mine = localStorage.getItem("channel"); } catch (e) {}
const $ = id => document.getElementById(id);
const el = (tag, text, cls) => { const e = document.createElement(tag); e.textContent = text; if (cls) e.className = cls; return e; };
const time = ms => {
  if (!ms) return "–";
  const cs = Math.round(ms / 10), s = (cs % 6000 / 100).toFixed(2);
  return cs < 6000 ? s : Math.floor(cs / 6000) + ":" + s.padStart(5, "0");
};
const run = (first, n) => n == 1 ? "okrążenie " + first : "okrążenia " + first + "–" + (first + n - 1);
function rows(box, list) {
  box.replaceChildren(...list.map(([name, ms, note]) => {
    const r = el("div", "", "row");
    r.append(el("span", name), el("b", time(ms)));
    if (ms && note) r.append(el("small", note));
    return r;
  }));
}
function table(box, head, body) {
  const h = document.createElement("tr");
  h.append(...head.map(x => { const t = el("th", x); t.scope = "col"; return t; }));
  box.replaceChildren(h, ...body.map(cells => { const r = document.createElement("tr"); r.append(...cells); return r; }));
}
let lapsKey = "";
let shown = 0;   // the channel on the screen
function show(s) {
  $("bp").className = s.backpack ? "ok" : "";
  $("bp").textContent = s.backpack ? "Aparatura połączona" + " | OSD: " + s.names[s.osd] + (s.volts ? ", " + s.volts.toFixed(1) + " V" : ", brak napięcia") : "Nie widzę aparatury. Czasy i tak się zapisują.";
  if (!$("ch").children.length) s.names.forEach((n, i) => {
    const b = el("button", n);
    b.onclick = () => {
      mine = String(i);
      try { localStorage.setItem("channel", mine); } catch (e) {}
      load();
    };
    $("osd").append(new Option(n, i));
    $("ch").append(b);
  });
  [...$("ch").children].forEach((b, i) => b.setAttribute("aria-pressed", i == s.channel));
  if (document.activeElement != $("osd")) $("osd").value = s.osd;
  shown = s.channel;
  const c = s.batteries[0], r = s.record;
  $("curT").textContent = "Bateria " + c.number + " na " + s.names[s.channel];
  $("hint").textContent = s.full ? "Pamięć pełna: nowe czasy się nie zapisują. Pobierz CSV i usuń czasy."
    : s.waiting ? "Czekam na pierwszy przelot przez bramkę. Od niego liczę okrążenia."
    : s.channel == s.osd ? "Pełną baterię wykrywam sam z telemetrii. Jeśli się nie uda, naciśnij przed startem."
    : "Naciśnij po zmianie baterii, zanim wystartujesz.";
  $("new").textContent = "Nowa bateria na " + s.names[s.channel];
  $("new").disabled = s.waiting;
  $("rankT").textContent = "Ranking " + s.names[s.channel];
  const top = s.ranking[0];
  $("fast").replaceChildren("Najszybszy czas", el("b", top ? time(top.ms) : "–"), top ? "bateria " + top.battery + ", okrążenie " + top.lap : "Jeszcze bez okrążeń");
  table($("rank"), top ? ["Miejsce", "Czas", "Bateria", "Okrążenie"] : [], s.ranking.map((x, i) =>
    [el("td", i + 1), el("td", time(x.ms), i ? "" : "fast"), el("td", x.battery), el("td", x.lap)]));
  rows($("cur"), [
    ["Najlepsze 3 pod rząd", c.three, run(c.first3, 3)],
    ["Najlepsze 2 pod rząd", c.two, run(c.first2, 2)],
    ["Najlepsze okrążenie", c.one, run(c.first1, 1)]]);
  rows($("rec"), [
    ["Najlepsze 2 pod rząd", r.two, "bateria " + r.in2],
    ["Najlepsze 3 pod rząd", r.three, "bateria " + r.in3]]);
  const key = s.channel + ":" + c.number + ":" + s.laps;   // drawn again only when changed: a tap on a button is never lost
  if (key != lapsKey) {
    if (lapsKey && !lapsKey.startsWith(s.channel + ":" + c.number + ":")) $("lapMsg").textContent = "";
    lapsKey = key;
    table($("laps"), s.laps.length ? ["Okrążenie", "Czas", ""] : [], s.laps.map((ms, i) => {
      const b = el("button", "Usuń", "del"), d = el("td", "");
      b.setAttribute("aria-label", "Usuń okrążenie " + (i + 1));
      b.onclick = () => removeLap(s.channel, s.laps, i);
      d.append(b);
      return [el("td", i + 1), el("td", time(ms), ms == c.one ? "fast" : ""), d];
    }).reverse());
  }
  table($("bats"), ["Nr", "Okr.", "Najlepsze", "2 pod rząd", "3 pod rząd"], s.batteries.map(b => [el("td", b.number), el("td", b.laps),
    el("td", time(b.one), b.one && b.one == r.one ? "fast" : ""), el("td", time(b.two), b.two && b.two == r.two ? "fast" : ""),
    el("td", time(b.three), b.three && b.three == r.three ? "fast" : "")]));
  $("info").textContent = "Z ESP RSSI: " + s.lines + " | wysłane: " + s.sent + " | czeka: " + s.queued + " | błędy: " + s.failed +
    " | pominięte: " + s.dropped + " | ostatnio: " + s.last + " | odpowiedź: " + s.reply;
}
async function load() {
  const asked = mine;
  try {
    const s = await (await fetch("/state" + (asked === null ? "" : "?c=" + asked), {signal: AbortSignal.timeout(6000)})).json();
    fails = 0;
    if (asked === mine) show(s);   // else another channel was picked meanwhile
  } catch (e) {   // one late answer is normal with several phones
    if (++fails >= 2) { $("bp").className = ""; $("bp").textContent = "Brak połączenia z bramką"; }
  }
}
async function act(url, args) {
  try {
    const r = await fetch(url, {method: "POST", body: new URLSearchParams(args || {})});
    $("msg").textContent = r.ok ? "" : await r.text();
    await load();
    return r.ok;
  } catch (e) { $("bp").className = ""; $("bp").textContent = "Brak połączenia z bramką"; }
}
// A false pass splits a lap in two: without it, its time belongs to the next lap.
async function removeLap(ch, laps, i) {
  const n = i + 1, next = laps[i + 1];
  if (!confirm("Usunąć okrążenie " + n + " (" + time(laps[i]) + ")? Nie da się tego cofnąć.\n\n" + (next
    ? "Jego czas doliczy się do okrążenia " + (n + 1) + ": " + time(laps[i]) + " + " + time(next) + " = " + time(laps[i] + next) + ". Będzie ono okrążeniem " + n + "."
    : "Jego czas doliczy się do następnego okrążenia, które przelecisz."))) return;
  try {
    const r = await fetch("/delete", {method: "POST", body: new URLSearchParams({c: ch, n, ms: laps[i]})});
    $("lapMsg").textContent = r.ok ? "Usunięte okrążenie " + n + (next ? "" : ". Jego czas doliczę do następnego.") : await r.text();
  } catch (e) { $("lapMsg").textContent = "Brak połączenia z bramką"; }
  load();
}
$("new").onclick = () => act("/battery", {c: shown});
$("osd").onchange = async () => { const c = $("osd").value; $("osd").blur(); await act("/osd", {c}); };
$("clear").onclick = () => { if (confirm("Usunąć wszystkie czasy ze wszystkich kanałów? Tego nie da się cofnąć.")) act("/clear"); };
$("f").onsubmit = async e => { e.preventDefault(); if (await act("/send", {t: $("t").value})) $("msg").textContent = "W kolejce do wysłania"; };
// ---- the radio whose backpack the gate may fetch ----
function showRadio(r) {
  const names = [...new Set([r.name, ...r.found])].filter(Boolean), s = $("radio");
  s.replaceChildren(new Option("nie wybrano", ""), ...names.map(n => new Option(n, n)));
  s.value = r.name;
  $("scan").disabled = r.scanning;
  if (r.scanning) $("radioMsg").textContent = "Szukam…";
  else if (r.scanned) $("radioMsg").textContent = r.found.length ? "Znalezione: " + r.found.length + ". Wybierz swoją z listy." : "Nie widzę żadnego backpacka z własną siecią.";
}
async function radios(scan) {
  try {
    const r = await (await fetch("/radios" + (scan ? "?scan=1" : ""), {signal: AbortSignal.timeout(6000)})).json();
    showRadio(r);
    if (r.scanning) setTimeout(radios, 1500);
  } catch (e) { $("radioMsg").textContent = "Brak połączenia, próbuję dalej…"; if ($("radioBox").open) setTimeout(radios, 2000); }
}
$("radioBox").ontoggle = () => { if ($("radioBox").open) radios(); };
$("scan").onclick = () => radios(true);
$("radio").onchange = async () => {
  try {
    const r = await fetch("/radio", {method: "POST", body: new URLSearchParams({n: $("radio").value})});
    $("radioMsg").textContent = r.ok ? "Zapisane" : await r.text();
  } catch (e) { $("radioMsg").textContent = "Brak połączenia z bramką"; }
};
// ---- calibration: polled only while its section is open ----
let calCh = null, calEdited = false, calWas = 0;
const db = x => x <= -990 ? null : (x / 10).toFixed(1);
function showCal(k) {
  if (calCh !== k.channel) { calCh = k.channel; calEdited = false; calWas = 0; $("calMsg").textContent = ""; }
  const name = $("ch").children[k.channel].textContent, busy = k.left > 0;
  $("calT").textContent = "Kanał " + name;
  $("calNow").textContent = k.live ? db(k.level) ?? "–" : "–";
  $("fill").style.width = (k.live ? Math.min(100, Math.max(0, k.level / 6)) : 0) + "%";
  $("fill").className = k.level >= k.enter ? "over" : "";
  $("mark").style.left = k.enter / 6 + "%";
  for (const b of document.querySelectorAll("[data-w]")) {
    const w = b.dataset.w, mine = busy && k.on == k.channel && k.what == w;
    b.disabled = busy || !k.live;
    $(w).textContent = mine ? "Mierzę, jeszcze " + Math.ceil(k.left / 1000) + " s. Najwyżej: " + (db(k[w]) ?? "–") + " dB"
      : db(k[w]) ? "Najwyżej: " + db(k[w]) + " dB" : "";
  }
  if (calWas && !busy && db(k.near) && db(k.in)) {   // a measurement has just ended and both are there
    const gap = (k.in - k.near) / 10;
    if (k.in >= 500) $("calMsg").textContent = "Sygnał w bramce jest za mocny i przesterowuje odbiornik. Zmniejsz moc VTX do najniższej albo odepnij antenę od ESP RSSI (ona tylko odbiera) i zrób oba pomiary jeszcze raz.";
    else if (gap < 4) $("calMsg").textContent = "W bramce jest tylko " + gap.toFixed(1) + " dB więcej niż na reszcie toru. To za mało, żeby je odróżnić. Odepnij antenę od ESP RSSI albo przysuń ją do miejsca przelotu i zmierz ponownie.";
    else {
      $("enter").value = Math.max(2, Math.min(60, Math.round((k.in + k.near) / 10) / 2));
      calEdited = true;
      $("calMsg").textContent = "Proponowany próg: " + $("enter").value + " dB, w połowie między pomiarami. Naciśnij Zapisz.";
    }
  }
  calWas = busy && k.on == k.channel;
  if (!calEdited) { $("enter").value = k.enter / 10; $("minlap").value = k.minlap / 10; }
  $("calState").textContent = !k.live ? "Brak danych z ESP RSSI. Sprawdź przewód ESP RSSI D4 → ESP WiFi D5 i czy ESP RSSI ma nowy program."
    : k.confirmed ? "Bramka działa z progiem " + k.enter / 10 + " dB."
    : "Bramka nie potwierdziła ustawień. Jeśli to nie zniknie po kilku sekundach, sprawdź przewód ESP WiFi D4 → ESP RSSI D5.";
}
async function calLoop() {
  if ($("calBox").open && $("ch").children.length) {
    try {
      const asked = shown, k = await (await fetch("/cal?c=" + asked, {signal: AbortSignal.timeout(4000)})).json();
      if (asked == shown) showCal(k);
    } catch (e) { $("calState").textContent = "Brak połączenia z bramką"; }
  }
  setTimeout(calLoop, 400);
}
async function calAct(url, args) {
  try {
    const r = await fetch(url, {method: "POST", body: new URLSearchParams(args)});
    $("calMsg").textContent = r.ok ? "" : await r.text();
    return r.ok;
  } catch (e) { $("calMsg").textContent = "Brak połączenia z bramką"; }
}
for (const b of document.querySelectorAll("[data-w]")) b.onclick = () => calAct("/measure", {c: shown, w: b.dataset.w});
$("enter").oninput = $("minlap").oninput = () => { calEdited = true; };
$("calSave").onclick = async () => {
  if (await calAct("/cal", {c: shown, enter: $("enter").value, minlap: $("minlap").value})) { calEdited = false; $("calMsg").textContent = "Zapisane"; }
};
calLoop();
(async function loop() { await load(); setTimeout(loop, 1500); })();
</script></body></html>)HTML";
