var e=`<ul id="errors" class="errors"></ul>

<div class="card target">
  <button id="target-down" class="step" aria-label="Lower target">&minus;</button>
  <div>
    <div class="label">Target</div>
    <div id="target" class="big">--</div>
  </div>
  <button id="target-up" class="step" aria-label="Raise target">+</button>
</div>
<p id="target-message" class="message"></p>

<div class="card grid">
  <div>
    <div class="label">Temperature</div>
    <div id="current">--</div>
  </div>
  <div>
    <div class="label">Humidity</div>
    <div id="humidity">--</div>
  </div>
  <div>
    <div class="label">Heating</div>
    <div id="heating">--</div>
  </div>
  <div>
    <div class="label">Override</div>
    <div id="override">None</div>
  </div>
</div>

<div class="card">
  <label for="mode" class="label">Mode</label>
  <select id="mode">
    <option value="off">Off</option>
    <option value="auto">Schedule</option>
    <option value="manual">Manual</option>
    <option value="away">Away</option>
  </select>
</div>
`,t=1440;function n(e){return document.getElementById(e)}function r(e){return e==null?`--`:`${(e/10).toFixed(1)} °C`}function i(e){return e.substring(11,16)}function a(e){return`${String(Math.floor(e/60)).padStart(2,`0`)}:${String(e%60).padStart(2,`0`)}`}function o(e){let[t,n]=e.split(`:`).map(Number);return t*60+n}function s(e,t,n){e.textContent=t,e.className=`message ${n||``}`}function c(e,t,n){let r=document.createElement(e);return t&&(r.className=t),n!==void 0&&(r.textContent=n),r}function l(e,t,n,r){let i=c(`button`,e,t);return i.type=`button`,n&&i.setAttribute(`aria-label`,n),i.addEventListener(`click`,r),i}async function u(e,t,n){let r={method:e,headers:{}};n!==void 0&&(r.headers[`Content-Type`]=`application/json`,r.body=JSON.stringify(n));let i=await fetch(t,r),a=await i.json().catch(()=>({}));if(!i.ok)throw Error(a.error||`HTTP ${i.status}`);return a}var ee={no_time:`No time: schedule unavailable`,schedule_empty:`Schedule empty`,sensor:`Sensor error`},d=null,f=null;function te(e){return e.mode===`manual`||e.mode===`auto`&&!e.errors.includes(`no_time`)&&!e.errors.includes(`schedule_empty`)}function ne(e){n(`errors`).replaceChildren(...e.map(e=>{let t=document.createElement(`li`);return t.textContent=ee[e]||e,t}))}function re(e){e.overrideActive?n(`override`).textContent=`${r(e.overrideTempX10)} until ${i(e.overrideUntil)}`:n(`override`).textContent=`None`}function ie(e){f=e,ne(e.errors),n(`target`).textContent=r(e.targetX10),n(`current`).textContent=r(e.currentTempX10),n(`humidity`).textContent=e.humidity===null?`--`:`${e.humidity} %`,n(`heating`).textContent=e.heating?`On`:`Off`,re(e);let t=te(e);n(`target-down`).disabled=!t,n(`target-up`).disabled=!t,document.activeElement!==n(`mode`)&&(n(`mode`).value=e.mode)}async function p(e){if(!f)return;let t=n(`target-message`);try{let n=await u(`POST`,`/api/target`,{targetX10:f.targetX10+e*5});s(t,``),d.applyState(n)}catch(e){s(t,e.message,`error`)}}async function ae(){let e=n(`target-message`);try{let t=await u(`POST`,`/api/mode`,{mode:n(`mode`).value});s(e,``),d.applyState(t)}catch(t){s(e,t.message,`error`),await d.refreshState()}}var oe={html:e,init(e){d=e,n(`target-down`).addEventListener(`click`,()=>p(-1)),n(`target-up`).addEventListener(`click`,()=>p(1)),n(`mode`).addEventListener(`change`,ae)},onState:ie},se=`<div id="presets" class="presets"></div>
<p id="presets-message" class="message"></p>

<div class="card week">
  <div class="day-row">
    <span></span>
    <div class="scale">
      <span style="left: 0%">0h</span>
      <span style="left: 25%">6h</span>
      <span style="left: 50%">12h</span>
      <span style="left: 75%">18h</span>
      <span style="left: 100%">24h</span>
    </div>
  </div>
  <div id="days"></div>
  <p class="hint">Tap a timeline to start a slot. Drag a marker to move it, tap it to edit.</p>
</div>

<div class="card save-bar">
  <button id="save-schedule" type="button" class="primary" disabled>Save schedule</button>
  <p id="schedule-message" class="message"></p>
</div>
`,m=6,h=[`Monday`,`Tuesday`,`Wednesday`,`Thursday`,`Friday`,`Saturday`,`Sunday`],g=15,ce={0:`#3f51b5`,1:`#f9a825`},le=`#78909c`,ue=h.map(e=>e.slice(0,3)),_=null,v=null,y=[],b=null,x=!1,S={min:50,max:280},C=[],w=null,T=null;function E(e){return ce[e]||le}function de(e){let t=y.find(t=>t.id===e);return t?t.name:`Preset ${e}`}function D(e){return`${e/t*100}%`}function O(e){return Math.round(e/g)*g}function k(e,n){let r=e.getBoundingClientRect();return Math.min(Math.max((n-r.left)/r.width,0),1)*t}function fe(e){let t=c(`div`,`card target preset`);t.style.setProperty(`--preset-color`,E(e.id));let n=l(`step`,`−`,`Lower ${e.name}`,()=>j(e,-1)),i=l(`step`,`+`,`Raise ${e.name}`,()=>j(e,1));n.disabled=e.tempX10-5<S.min,i.disabled=e.tempX10+5>S.max;let a=c(`div`);return a.append(c(`div`,`label`,e.name),c(`div`,`big`,r(e.tempX10))),t.append(n,a,i),t}function A(){n(`presets`).replaceChildren(...y.map(fe))}async function j(e,t){let r=n(`presets-message`);try{let n=e.tempX10+t*5;Object.assign(e,await u(`PUT`,`/api/presets/${e.id}`,{tempX10:n})),s(r,``),A(),await _.refreshState()}catch(e){s(r,e.message,`error`)}}function M(e){return b[e].sort((e,t)=>e.startMin-t.startMin)}function N(e){for(let t=1;t<=h.length;t++){let n=b[(e+h.length-t)%h.length];if(n.length>0)return n[n.length-1].presetId}return null}function pe(e,t){let n=b[e].filter(e=>e.startMin<=t);return n.length>0?n[n.length-1].presetId:N(e)}function me(e){let t=y.findIndex(t=>t.id===e);return y[(t+1)%y.length].id}function P(e,t,n){let r=c(`div`,n===null?`segment empty`:`segment`);return r.style.left=D(e),r.style.width=D(t-e),n!==null&&(r.style.background=E(n)),r}function he(e,t){let n=c(`button`,`handle`);return n.type=`button`,n.dataset.index=t,n.dataset.time=a(e.startMin),n.style.left=D(e.startMin),n.classList.toggle(`selected`,w!==null&&w.slot===e),n.setAttribute(`aria-label`,`${a(e.startMin)}, ${de(e.presetId)}`),n}function ge(e){let{bar:n,segments:r,now:i}=C[e],a=b[e],o=[],s=0,c=N(e);for(let e of a)e.startMin>s&&o.push(P(s,e.startMin,c)),s=e.startMin,c=e.presetId;o.push(P(s,t,c)),r.replaceChildren(...o),n.replaceChildren(r,...a.map(he),i)}function _e(e,t){let r=c(`input`);return r.type=`time`,r.required=!0,r.value=a(t.startMin),r.setAttribute(`aria-label`,`Start time`),r.addEventListener(`change`,()=>{if(!r.value)return;let i=o(r.value);b[e].some(e=>e!==t&&e.startMin===i)?(s(n(`schedule-message`),`Another slot already starts at that time.`,`error`),r.value=a(t.startMin)):(t.startMin=i,H(),F())}),r}function ve(e){let t=c(`div`,`choice`);for(let n of y){let r=l(`chip`,n.name,void 0,()=>{e.presetId=n.id,H(),F()});r.style.setProperty(`--preset-color`,E(n.id)),r.setAttribute(`aria-pressed`,String(e.presetId===n.id)),t.append(r)}return t}function ye(e){let{editor:t}=C[e];if(t.hidden=w===null||w.day!==e,t.hidden){t.replaceChildren();return}let{slot:n}=w,r=l(`remove`,`×`,`Remove slot`,()=>B(e,n));t.replaceChildren(_e(e,n),ve(n),r)}function F(){C.forEach((e,t)=>M(t)),C.forEach((e,t)=>{ge(t),ye(t)}),I()}function be(){if(!v||!v.time)return null;let e=v.time;return{weekday:(new Date(`${e.substring(0,10)}T00:00:00Z`).getUTCDay()+6)%7,minute:Number(e.substring(11,13))*60+Number(e.substring(14,16))}}function I(){let e=be();C.forEach((t,n)=>{t.now.hidden=e===null||e.weekday!==n,t.now.hidden||(t.now.style.left=D(e.minute))})}function L(e,t){w=t===null?null:{day:e,slot:t},F()}function R(e,t){L(e,w!==null&&w.slot===t?null:t)}function xe(e,t){let r=b[e],i=r.find(e=>e.startMin===t);if(i){L(e,i);return}if(r.length>=m){s(n(`schedule-message`),`At most ${m} slots per day.`,`error`);return}let a={startMin:t,presetId:me(pe(e,t))};r.push(a),H(),L(e,a)}function z(e,n,r){let i=M(e),a=i.indexOf(n),o=a>0?i[a-1].startMin+g:0,s=a<i.length-1?i[a+1].startMin-g:t-g,c=Math.min(Math.max(r,o),s);return o>s||c===n.startMin?!1:(n.startMin=c,H(),!0)}function B(e,t){b[e].splice(b[e].indexOf(t),1),w=null,H(),F()}function V(e,t){let n=t.closest(`.handle`);return n?b[e][Number(n.dataset.index)]:null}function Se(e,n){e.addEventListener(`pointerdown`,t=>{T={slot:V(n,t.target),x:t.clientX,moved:!1},e.setPointerCapture(t.pointerId)}),e.addEventListener(`pointermove`,t=>{if(!T||!T.slot||!T.moved&&Math.abs(t.clientX-T.x)<4)return;let r=!T.moved;r&&(T.moved=!0,w={day:n,slot:T.slot}),(z(n,T.slot,O(k(e,t.clientX)))||r)&&F()}),e.addEventListener(`pointerup`,r=>{if(!T)return;let{slot:i,moved:a,x:o}=T;T=null,i&&!a?R(n,i):!i&&Math.abs(r.clientX-o)<6&&xe(n,Math.min(O(k(e,r.clientX)),t-g))}),e.addEventListener(`pointercancel`,()=>{T=null}),e.addEventListener(`click`,e=>{let t=V(n,e.target);t&&e.detail===0&&R(n,t)}),e.addEventListener(`keydown`,t=>{let r=V(n,t.target);r&&(t.key===`ArrowLeft`||t.key===`ArrowRight`?(t.preventDefault(),w={day:n,slot:r},z(n,r,r.startMin+(t.key===`ArrowLeft`?-15:g)),F(),e.querySelector(`.handle.selected`).focus()):(t.key===`Delete`||t.key===`Backspace`)&&B(n,r))})}function Ce(e){let t=c(`div`,`day-row`),n=c(`div`,`bar`),r=c(`div`,`editor`);return n.setAttribute(`aria-label`,`${h[e]} timeline`),Se(n,e),t.append(c(`span`,`day-name`,ue[e]),n,r),C[e]={bar:n,editor:r,segments:c(`div`,`segments`),now:c(`div`,`now`)},t}function we(){C=[],n(`days`).replaceChildren(...h.map((e,t)=>Ce(t))),F()}function H(){x=!0,n(`save-schedule`).disabled=!1,s(n(`schedule-message`),`Unsaved changes.`)}async function U(){let[e,t,r]=await Promise.all([u(`GET`,`/api/presets`),u(`GET`,`/api/schedule`),u(`GET`,`/api/settings`)]);y=e,S={min:r.minTempX10,max:r.maxTempX10},b=t.days,x=!1,w=null,n(`save-schedule`).disabled=!0,A(),we()}async function Te(){let e=n(`schedule-message`);try{b=(await u(`PUT`,`/api/schedule`,{days:b})).days,x=!1,w=null,n(`save-schedule`).disabled=!0,F(),s(e,`Saved.`,`ok`),await _.refreshState()}catch(t){s(e,t.message,`error`)}}var Ee={html:se,init(e){_=e,n(`save-schedule`).addEventListener(`click`,Te)},async open(){s(n(`presets-message`),``),x||(s(n(`schedule-message`),``),await U())},async onConfigChanged(){x||await U()},onState(e){v=e,C.length>0&&I()}},De=`<form id="settings-form" class="card">
  <label
    >Away temperature (&deg;C)
    <input name="awayTempX10" type="number" step="0.5" required />
  </label>
  <label
    >Frost temperature (&deg;C)
    <input name="frostTempX10" type="number" step="0.5" required />
  </label>
  <label
    >Minimum temperature (&deg;C)
    <input name="minTempX10" type="number" step="0.5" required />
  </label>
  <label
    >Maximum temperature (&deg;C)
    <input name="maxTempX10" type="number" step="0.5" required />
  </label>
  <label
    >Sensor offset (&deg;C)
    <input name="sensorOffsetX10" type="number" step="0.1" required />
  </label>
  <label
    >Hysteresis (&plusmn; &deg;C)
    <input name="hysteresisX10" type="number" step="0.1" min="0" required />
  </label>
  <label
    >Device name
    <input
      name="deviceName"
      maxlength="31"
      pattern="[A-Za-z0-9]([A-Za-z0-9\\-]*[A-Za-z0-9])?"
      required
    />
  </label>
  <button type="submit">Save</button>
  <p id="settings-message" class="message"></p>
</form>
<form id="mqtt-form" class="card">
  <h2>Home Assistant (MQTT)</h2>
  <label
    >Broker host (empty to disable)
    <input name="host" maxlength="63" autocomplete="off" />
  </label>
  <label
    >Port
    <input name="port" type="number" min="1" max="65535" required />
  </label>
  <label
    >User
    <input name="user" maxlength="32" autocomplete="off" />
  </label>
  <label
    >Password
    <input name="password" type="password" maxlength="64" autocomplete="new-password" />
  </label>
  <p id="mqtt-status" class="label"></p>
  <button type="submit">Save</button>
  <p id="mqtt-message" class="message"></p>
</form>
`,W=[`awayTempX10`,`frostTempX10`,`minTempX10`,`maxTempX10`,`sensorOffsetX10`,`hysteresisX10`],G=null;async function K(){let e=await u(`GET`,`/api/settings`),t=n(`settings-form`);for(let n of W)t.elements[n].value=e[n]/10;t.elements.deviceName.value=e.deviceName}function Oe(){let e=n(`settings-form`),t={deviceName:e.elements.deviceName.value.trim()};for(let n of W)t[n]=Math.round(parseFloat(e.elements[n].value)*10);return t}async function ke(e){e.preventDefault();let t=n(`settings-message`);try{await u(`PUT`,`/api/settings`,Oe()),s(t,`Saved.`,`ok`),await G.refreshState()}catch(e){s(t,e.message,`error`)}}var Ae={disabled:`Disabled`,connecting:`Connecting to the broker...`,connected:`Connected`};async function q(){let e=await u(`GET`,`/api/mqtt`),t=n(`mqtt-form`);t.elements.host.value=e.host,t.elements.port.value=e.port,t.elements.user.value=e.user,t.elements.password.value=``,t.elements.password.placeholder=e.hasPassword?`Unchanged`:``,n(`mqtt-status`).textContent=`Status: ${Ae[e.status]||e.status}`}function je(){let e=n(`mqtt-form`),t={host:e.elements.host.value.trim(),port:Number(e.elements.port.value),user:e.elements.user.value.trim()};return e.elements.password.value!==``&&(t.password=e.elements.password.value),t}async function Me(e){e.preventDefault();let t=n(`mqtt-message`);try{await u(`PUT`,`/api/mqtt`,je()),s(t,`Saved.`,`ok`),await q()}catch(e){s(t,e.message,`error`)}}var Ne={html:De,init(e){G=e,n(`settings-form`).addEventListener(`submit`,ke),n(`mqtt-form`).addEventListener(`submit`,Me)},async open(){s(n(`settings-message`),``),s(n(`mqtt-message`),``),await Promise.all([K(),q()])},onConfigChanged:K},Pe=2e3,J={dashboard:oe,schedule:Ee,settings:Ne},Y={"/":`dashboard`,"/schedule":`schedule`,"/settings":`settings`},X=null,Z=null;function Fe(e){n(`clock`).textContent=e.time?i(e.time):`--:--`;for(let t of Object.values(J))t.onState?.(e)}async function Q(){let e=await u(`GET`,`/api/info`);n(`device-name`).textContent=e.deviceName,document.title=e.deviceName}async function Ie(){await Q(),await J[Z].onConfigChanged?.()}async function Le(){try{let e=await u(`GET`,`/api/state`);Fe(e),X!==null&&e.configVersion!==X&&await Ie(),X=e.configVersion}catch{n(`clock`).textContent=`offline`}}async function Re(){await Le(),setTimeout(Re,Pe)}async function ze(e){Z=e;for(let t of document.querySelectorAll(`.tab`))t.classList.toggle(`active`,t.dataset.tab===e);for(let t of document.querySelectorAll(`.panel`))t.hidden=t.id!==e;await J[e].open?.()}function $(){let e=location.pathname.replace(/(.)\/+$/,`$1`);return e in Y||history.replaceState(null,``,`/`),ze(Y[e]||`dashboard`)}function Be(e){if(e.button!==0||e.metaKey||e.ctrlKey||e.shiftKey||e.altKey)return;e.preventDefault();let t=e.currentTarget.getAttribute(`href`);t!==location.pathname&&history.pushState(null,``,t),$()}function Ve(){let e={refreshState:Le,applyState:Fe};for(let[t,r]of Object.entries(J))n(t).innerHTML=r.html,r.init(e)}function He(){for(let e of document.querySelectorAll(`.tab`))e.addEventListener(`click`,Be);window.addEventListener(`popstate`,$)}async function Ue(){Ve(),He(),$(),Q().catch(()=>{}),await Re()}Ue();