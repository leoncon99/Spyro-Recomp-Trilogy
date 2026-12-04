"use strict";

/* Landscapes behind the library cards, one mood per game. Drawn for this
 * app (no game art): shapes only, coloured from the card's palette.
 * viewBox 600 × 760, anchored at the bottom; the gem sits in the top third
 * and the title in the bottom third, so the detail lives in between. Slow ambient
 * motion (clouds, stars, water, flags) runs only on the selected card. */
const SCENES = {
  /* Spyro the Dragon: a golden evening, castle towers, low sun */
  spyro1: `
<svg class="scene" viewBox="0 0 600 760" preserveAspectRatio="xMidYMax slice" aria-hidden="true">
  <defs>
    <radialGradient id="s1sun" cx="50%" cy="50%" r="50%">
      <stop offset="0" stop-color="#fff4cf"/><stop offset=".45" stop-color="#ffd98a" stop-opacity=".9"/>
      <stop offset="1" stop-color="#ffb36b" stop-opacity="0"/>
    </radialGradient>
    <linearGradient id="s1far" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#d9708a"/><stop offset="1" stop-color="#a84a72"/>
    </linearGradient>
  </defs>
  <g transform="translate(0 -120)">
  <g class="amb-rays" style="transform-origin:300px 470px">
    ${Array.from({ length: 12 }, (_, i) => `<path d="M300 470 L${300 + 420 * Math.cos(i * Math.PI / 6 - 0.06)} ${470 + 420 * Math.sin(i * Math.PI / 6 - 0.06)} L${300 + 420 * Math.cos(i * Math.PI / 6 + 0.06)} ${470 + 420 * Math.sin(i * Math.PI / 6 + 0.06)}Z" fill="#fff1c9" opacity=".10"/>`).join("")}
  </g>
  <circle cx="300" cy="470" r="190" fill="url(#s1sun)"/>
  <circle cx="300" cy="470" r="62" fill="#fff0c4" opacity=".85"/>
  <g class="amb-drift-slow" fill="#ffe0c2" opacity=".35">
    <ellipse cx="110" cy="250" rx="70" ry="14"/><ellipse cx="150" cy="238" rx="40" ry="12"/>
    <ellipse cx="500" cy="300" rx="80" ry="15"/><ellipse cx="460" cy="290" rx="44" ry="12"/>
  </g>
  <g class="amb-birds" fill="none" stroke="#7a3157" stroke-width="3" stroke-linecap="round" opacity=".7">
    <path d="M150 330 q8 -8 16 0 q8 -8 16 0"/><path d="M188 312 q6 -6 12 0 q6 -6 12 0"/><path d="M420 350 q7 -7 14 0 q7 -7 14 0"/>
  </g>
  <path d="M0 520 C 80 470 150 480 230 505 S 380 470 450 490 S 560 470 600 485 L600 760 L0 760Z" fill="url(#s1far)" opacity=".75"/>
  <!-- castle on the left -->
  <g fill="#8a3a62">
    <rect x="58" y="430" width="34" height="110"/><path d="M52 432 L75 384 L98 432Z"/>
    <rect x="98" y="460" width="58" height="80"/>
    <path d="M98 460 h10 v-12 h10 v12 h10 v-12 h10 v12 h8 v-12 h10 v12"/>
    <rect x="150" y="410" width="30" height="130"/><path d="M145 412 L165 360 L185 412Z"/>
    <rect x="160" y="440" width="9" height="16" fill="#ffd98a" opacity=".85"/>
    <rect x="70" y="460" width="8" height="14" fill="#ffd98a" opacity=".7"/>
  </g>
  <g fill="#8a3a62"><rect x="74" y="352" width="2.5" height="34"/><rect x="164" y="328" width="2.5" height="34"/></g>
  <path class="amb-flag" d="M76.5 354 l22 6 -22 7Z" fill="#f5b82e"/>
  <path class="amb-flag amb-flag2" d="M166.5 330 l22 6 -22 7Z" fill="#f5b82e"/>
  <!-- castle on the right -->
  <g fill="#7a3157">
    <rect x="452" y="420" width="38" height="120"/><path d="M446 422 L471 368 L496 422Z"/>
    <rect x="490" y="455" width="62" height="85"/>
    <path d="M490 455 h10 v-12 h10 v12 h10 v-12 h10 v12 h10 v-12 h12 v12"/>
    <rect x="465" y="448" width="9" height="16" fill="#ffd98a" opacity=".8"/>
  </g>
  <rect x="470" y="336" width="2.5" height="34" fill="#7a3157"/>
  <path class="amb-flag amb-flag3" d="M472.5 338 l22 6 -22 7Z" fill="#f5b82e"/>
  <path d="M0 560 C 120 520 220 540 300 556 S 470 520 600 548 L600 760 L0 760Z" fill="#8e3a5f"/>
  <path d="M0 610 C 140 575 260 600 330 612 S 500 585 600 600 L600 760 L0 760Z" fill="#6a2e4f"/>
  <g class="amb-dust" fill="#ffe3a3">
    <circle cx="90" cy="600" r="2.5"/><circle cx="210" cy="575" r="2"/><circle cx="380" cy="590" r="2.5"/>
    <circle cx="520" cy="570" r="2"/><circle cx="300" cy="545" r="1.8"/>
  </g>
  </g>
  <rect x="-10" y="620" width="620" height="160" fill="#6a2e4f"/>
</svg>`,

  /* Spyro 2: a summer forest with a waterfall, crystals and a portal */
  spyro2: `
<svg class="scene" viewBox="0 0 600 760" preserveAspectRatio="xMidYMax slice" aria-hidden="true">
  <defs>
    <linearGradient id="s2fall" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#e9fbff" stop-opacity=".9"/><stop offset="1" stop-color="#9fe6f2" stop-opacity=".7"/>
    </linearGradient>
    <radialGradient id="s2swirl" cx="50%" cy="55%" r="55%">
      <stop offset="0" stop-color="#e8fff8"/><stop offset=".5" stop-color="#7ee8cf"/><stop offset="1" stop-color="#2aa98a"/>
    </radialGradient>
  </defs>
  <g transform="translate(0 -120)">
  <g class="amb-drift" fill="#ffffff" opacity=".55">
    <ellipse cx="120" cy="150" rx="60" ry="18"/><ellipse cx="160" cy="138" rx="38" ry="16"/>
    <ellipse cx="470" cy="210" rx="70" ry="18"/><ellipse cx="430" cy="198" rx="40" ry="15"/>
  </g>
  <path d="M0 470 C 90 430 170 450 240 470 S 400 430 470 455 S 570 440 600 450 L600 760 L0 760Z" fill="#5fb7c4" opacity=".7"/>
  <!-- trees -->
  <g fill="#2c7f6a">
    <rect x="236" y="470" width="7" height="34" fill="#1f5c4d"/><circle cx="240" cy="458" r="24"/><circle cx="224" cy="470" r="16"/><circle cx="256" cy="470" r="16"/>
    <rect x="380" y="476" width="6" height="30" fill="#1f5c4d"/><circle cx="383" cy="466" r="20"/><circle cx="370" cy="476" r="13"/><circle cx="396" cy="476" r="13"/>
  </g>
  <!-- cliff with waterfall, left -->
  <path d="M-10 360 L60 330 L135 350 L150 420 L160 560 L-10 560Z" fill="#3f8f8f"/>
  <path d="M-10 360 L60 330 L135 350 L120 372 L50 360 L-10 384Z" fill="#5fb3a5"/>
  <rect x="78" y="352" width="34" height="200" fill="url(#s2fall)"/>
  <g class="amb-fall" stroke="#ffffff" stroke-width="3" stroke-linecap="round" opacity=".75">
    <path d="M86 352 V552" stroke-dasharray="14 22"/><path d="M96 352 V552" stroke-dasharray="20 18"/><path d="M105 352 V552" stroke-dasharray="10 26"/>
  </g>
  <ellipse cx="96" cy="556" rx="70" ry="16" fill="#9fe6f2" opacity=".8"/>
  <g class="amb-ripple" fill="none" stroke="#e9fbff" stroke-width="2" opacity=".7">
    <ellipse cx="96" cy="556" rx="30" ry="6"/><ellipse cx="96" cy="556" rx="48" ry="10"/>
  </g>
  <!-- portal, right -->
  <g>
    <path d="M440 560 V440 a60 60 0 0 1 120 0 V560 h-22 V444 a38 38 0 0 0 -76 0 V560Z" fill="#c9c3b0"/>
    <path d="M440 560 V440 a60 60 0 0 1 120 0" fill="none" stroke="#a39c86" stroke-width="5"/>
    <path d="M462 560 V444 a38 38 0 0 1 76 0 V560Z" fill="url(#s2swirl)" opacity=".9"/>
    <g class="amb-swirl" style="transform-origin:500px 478px" fill="none" stroke="#ffffff" stroke-width="3" stroke-linecap="round" opacity=".7">
      <path d="M500 478 m-24 0 a24 24 0 1 1 24 24"/><path d="M500 478 m-12 0 a12 12 0 1 1 12 12"/>
    </g>
  </g>
  <path d="M0 575 C 120 545 230 560 300 572 S 470 545 600 565 L600 760 L0 760Z" fill="#2f7d66"/>
  <!-- crystals -->
  <g class="amb-glow">
    <path d="M170 600 L182 548 L194 600Z" fill="#b8ffe8"/><path d="M186 604 L202 530 L216 604Z" fill="#33c9a0"/>
    <path d="M206 606 L216 566 L228 606Z" fill="#7ee8cf"/><path d="M202 530 L209 560 L196 560Z" fill="#ffffff" opacity=".6"/>
    <path d="M392 612 L404 570 L416 612Z" fill="#33c9a0"/><path d="M408 614 L420 584 L430 614Z" fill="#b8ffe8"/>
  </g>
  <path d="M0 630 C 140 600 260 620 340 630 S 500 605 600 620 L600 760 L0 760Z" fill="#1f5c4d"/>
  </g>
  <rect x="-10" y="620" width="620" height="160" fill="#1f5c4d"/>
</svg>`,

  /* Spyro 3: a starry night, dragon eggs on the hill, mist in the valley */
  spyro3: `
<svg class="scene" viewBox="0 0 600 760" preserveAspectRatio="xMidYMax slice" aria-hidden="true">
  <g transform="translate(0 -120)">
  <g fill="#ffffff">
    ${[[40, 60, 1.6], [120, 120, 1.2], [210, 40, 1.4], [330, 90, 1], [420, 50, 1.7], [520, 140, 1.2], [570, 60, 1],
       [60, 220, 1.1], [180, 260, 1.5], [470, 250, 1.3], [560, 300, 1], [30, 330, 1.2], [260, 180, 0.9], [380, 200, 1.1],
       [140, 380, 1], [500, 380, 1.4], [320, 30, 1.2], [90, 150, 0.9], [440, 120, 1]]
      .map(([x, y, r], i) => `<circle class="amb-star amb-star${i % 4}" cx="${x}" cy="${y}" r="${r * 1.4}"/>`).join("")}
  </g>
  <path class="amb-shoot" d="M380 80 l90 -36" stroke="#ffffff" stroke-width="2.5" stroke-linecap="round" opacity="0"/>
  <path d="M0 470 C 90 440 170 455 250 470 S 410 435 490 455 S 570 445 600 450 L600 760 L0 760Z" fill="#2e2168"/>
  <!-- distant castle with lit windows -->
  <g fill="#231a58">
    <rect x="360" y="400" width="26" height="80"/><path d="M355 402 L373 362 L391 402Z"/>
    <rect x="386" y="425" width="50" height="55"/><path d="M386 425 h8 v-10 h8 v10 h8 v-10 h8 v10 h8 v-10 h10 v10"/>
    <rect x="436" y="390" width="22" height="90"/><path d="M432 392 L447 356 L462 392Z"/>
  </g>
  <g class="amb-window" fill="#ffd98a"><rect x="369" y="420" width="7" height="11"/><rect x="443" y="410" width="6" height="10"/><rect x="405" y="445" width="6" height="10"/></g>
  <!-- trees, left -->
  <g fill="#1d1648">
    <path d="M40 520 L70 420 L100 520Z"/><path d="M80 525 L116 400 L152 525Z"/><path d="M140 528 L165 450 L190 528Z"/>
  </g>
  <ellipse class="amb-mist" cx="300" cy="512" rx="340" ry="26" fill="#b9aee0" opacity=".16"/>
  <path d="M0 560 C 110 530 220 548 300 560 S 470 530 600 552 L600 760 L0 760Z" fill="#2b1c58"/>
  <!-- dragon eggs on the hill -->
  <g class="amb-eggs" transform="translate(0 -34)">
    <g transform="translate(422 548)">
      <path d="M0 -44 C 22 -44 30 -10 30 4 C 30 22 16 30 0 30 C -16 30 -30 22 -30 4 C -30 -10 -22 -44 0 -44Z" fill="#f2d68a"/>
      <path d="M-28 -2 q14 -9 28 0 q14 9 28 0" fill="none" stroke="#c26a14" stroke-width="4"/>
      <circle cx="-10" cy="-20" r="4" fill="#33c9a0"/><circle cx="10" cy="-26" r="3" fill="#33c9a0"/><circle cx="2" cy="14" r="4" fill="#b086ff"/>
      <path d="M-14 -36 C -8 -42 4 -42 8 -38" stroke="#fff" stroke-width="3" fill="none" opacity=".6" stroke-linecap="round"/>
    </g>
    <g transform="translate(478 560) rotate(12)">
      <path d="M0 -34 C 17 -34 24 -8 24 4 C 24 18 12 24 0 24 C -12 24 -24 18 -24 4 C -24 -8 -17 -34 0 -34Z" fill="#b8ffe8"/>
      <path d="M-22 -6 h44 M-23 6 h46" stroke="#33c9a0" stroke-width="3.5"/>
      <path d="M-10 -26 C -5 -31 4 -31 7 -28" stroke="#fff" stroke-width="2.5" fill="none" opacity=".6" stroke-linecap="round"/>
    </g>
    <g transform="translate(372 566) rotate(-10)">
      <path d="M0 -30 C 15 -30 21 -7 21 4 C 21 16 10 21 0 21 C -10 21 -21 16 -21 4 C -21 -7 -15 -30 0 -30Z" fill="#eadcff"/>
      <path d="M-14 -14 l7 7 l7 -7 l7 7 l7 -7 M-19 4 l6 6 l6 -6 l7 6 l6 -6 l6 6" stroke="#b086ff" stroke-width="3" fill="none"/>
    </g>
  </g>
  <path d="M0 612 C 140 585 260 605 330 614 S 500 590 600 604 L600 760 L0 760Z" fill="#1c1240"/>
  </g>
  <rect x="-10" y="620" width="620" height="160" fill="#1c1240"/>
</svg>`,
};
