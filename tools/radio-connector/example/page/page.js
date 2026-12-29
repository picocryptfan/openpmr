// window.radioPage is put there by Dashboard before this script runs. It is the page's only way out.
// Dashboard adds "press" and "down" to every message by itself: this script can neither set nor see them.
const page = window.radioPage, $ = id => document.getElementById(id);
page.onmessage = data => { $('says').textContent = data.clock || data.why; };
page.onback = () => false;   // true: the page went back a step by itself; false: Dashboard leaves the page

$('time').onclick = () => page.send({ what: 'time' });
$('knob').onclick = () => page.send({ what: 'knob' });
$('message').onclick = () => page.send({ what: 'message' });   // a click comes when the finger leaves the key

// A held key: the page says when it starts and ends. While the finger is down Dashboard tells the connector so every 250 ms,
// and the connector ends the sending when that stops, whatever happens to this page.
let held = false;
function letGo() {
  if (!held) return;
  held = false;
  $('talk').className = '';
  page.send({ what: 'talk', on: false });
}
$('talk').onpointerdown = () => {
  letGo();
  held = true;
  $('talk').className = 'on';
  page.send({ what: 'talk', on: true });
};
$('talk').onpointerup = $('talk').onpointercancel = $('talk').onpointerleave = letGo;
document.addEventListener('visibilitychange', () => { if (document.hidden) letGo(); });
