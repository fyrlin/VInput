// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

// Original static backdrop for preview contrast. Draw once, independently of
// the replay. A fixed seed keeps screenshots comparable without external art.
(function (ctx) {
    "use strict";
    if (!ctx) return;
    var seed = 21;
    function random() {
        seed = (seed * 16807) % 2147483647;
        return seed / 2147483647;
    }
    function gradient(y, end, stops) {
        var g = ctx.createLinearGradient(0, y, 0, end);
        for (var i = 0; i < stops.length; i++) g.addColorStop(i / (stops.length - 1), stops[i]);
        return g;
    }
    function box(x, y, w, h, color) {
        ctx.fillStyle = color;
        ctx.fillRect(x, y, w, h);
    }
    function disc(x, y, radius, color) {
        ctx.beginPath();
        ctx.arc(x, y, radius, 0, 2 * Math.PI);
        ctx.fillStyle = color;
        ctx.fill();
    }
    function polygon(points, color) {
        ctx.beginPath();
        ctx.moveTo(points[0], points[1]);
        for (var i = 2; i < points.length; i += 2) ctx.lineTo(points[i], points[i+1]);
        ctx.fillStyle = color;
        ctx.fill();
    }
    var i, x, y;
    box(0, 0, 1600, 570, gradient(0, 560, ["#272052","#71458d","#df6296","#ff927e","#ffca94"]));
    for (i = 0; i < 260; i++) disc(random()*1600, random()*260, random()*1.4, "#ffe4df88");
    var glow = ctx.createRadialGradient(702, 393, 90, 702, 393, 460);
    glow.addColorStop(0, "#ffb460ac");
    glow.addColorStop(1, "#ff736000");
    box(0, 0, 1600, 560, glow);
    disc(702, 393, 149, gradient(244, 540, ["#fff7c0","#ffdc91","#ff8d80"]));
    for (i = 0; i < 68; i++) {
        x = random()*1800-200;
        y = random()*317+130;
        var width = 55+random()*260;
        polygon([x,y, x+width*0.68,y-2-random()*6, x+width,y], "#ffb79549");
    }
    for (i = 0; i < 7; i++) box(548, 406+i*19, 315, 2+i, "#ff887983");

    function tower(left, width, height, color, lit) {
        var top = 560-height;
        box(left, top, width, height, color);
        box(left+width*0.22, top-9, width*0.53, 10, color);
        if (!lit) return;
        box(left, top, 3, height, "#ff988963");
        if (height > 220) {
            box(left+width*0.55, top-54, 2, 50, color);
            disc(left+width*0.55+1, top-54, 2, "#ffc4bc");
            box(left, top+5, width, 3, "#e9709f");
        }
        for (var row = top+14; row < 554; row += 11) {
            for (var col = left+6; col < left+width-6; col += 9) {
                if (random() < 0.21) box(col, row, 5, 3, random() < 0.5 ? "#ffb580b0" : "#b695ee85");
            }
        }
    }
    for (x = 0; x < 1600; x += 24+random()*32) {
        tower(x, 35+random()*38, 22+random()*(Math.abs(x-700)*0.27+12), "#b95676", false);
    }
    for (x = 0; x < 1600; x += 35+random()*39) {
        tower(x, 44+random()*43, 28+random()*(Math.abs(x-700)*0.42+15), "#693a70", false);
    }
    [[-20,110,260],[90,97,145],[168,81,184],[286,58,197],[335,77,244],[414,40,130],
        [465,57,85],[853,48,93],[917,80,155],[999,69,273],[1082,52,209],[1150,93,322],
        [1163,66,368],[1245,73,170],[1359,120,255],[1498,112,151]].forEach(function (b) {
        tower(b[0], b[1], b[2], "#382658", true);
    });
    for (x = 0; x < 1600; x += 42) tower(x, 48, 10+random()*48, "#241e46", true);

    // Reflected skyline and broken streaks of light on the bay.
    ctx.save();
    ctx.translate(0, 1120);
    ctx.scale(1, -1);
    ctx.drawImage(ctx.canvas, 0, 220, 1600, 340, 0, 220, 1600, 340);
    ctx.restore();
    box(0, 560, 1600, 340, gradient(560, 900, ["#db649985","#452c6bda","#161329"]));
    for (i = 0; i < 1500; i++) {
        x = random()*1600;
        y = 560+random()*340;
        box(x, y, 5+random()*70, 1+random()*3, random() < 0.5 ? "#24154454" : "#f2abe52b");
    }
    for (i = 0; i < 200; i++) {
        y = random();
        box(682+(random()-0.5)*(130+260*y), 560+325*y, 6+random()*72, 1+random()*4, "#ffc18a85");
    }
    // Arched causeway, lamp posts and distant headlights.
    var ink = "#16132d";
    for (i = 0; i < 13; i++) {
        x = 1200+i*36;
        y = 579-i*3;
        box(x, y, 10, 26+i*7, ink);
        if (i%2 === 0) {
            box(x, y, 2, -20-i*2, ink);
            disc(x+1, y-20-i*2, 3, "#ffcb99");
        }
    }
    polygon([1145,582, 1600,527, 1600,570, 1145,591], ink);

    function palm(baseX, baseY, scale, tilt) {
        ctx.save();
        ctx.translate(baseX, baseY);
        ctx.scale(scale, Math.abs(scale));
        ctx.rotate(tilt);
        ctx.beginPath();
        ctx.moveTo(-26,0);
        ctx.quadraticCurveTo(-45,-360,25,-620);
        ctx.lineTo(42,-620);
        ctx.quadraticCurveTo(-14,-355,27,0);
        ctx.fillStyle = ink;
        ctx.fill();
        ctx.translate(33,-620);
        // Fronds follow bent spines, with individual tapered leaflets.
        for (var j = 0; j < 13; j++) {
            ctx.save();
            if (j%2) ctx.scale(-1,1);
            ctx.rotate(-1.25+0.38*Math.floor(j/2)+random()*0.22);
            var length = 200+random()*112, bend = 100+random()*85;
            for (var k = 0; k < 48; k++) {
                var t = k/48, u = (k+1)/48;
                var h = (20+random()*53)*Math.sin(Math.PI*t);
                var a = t*length, b = bend*t*t, c = length*u, d = bend*u*u;
                polygon([a-1,b-5, c+1,d-4, c+1,d+6, a-1,b+6], ink);
                polygon([a,b-4, c+5,d-3, c+h*0.87,d+h, c+2,d+14, a,b+10], ink);
            }
            ctx.restore();
        }
        ctx.restore();
    }
    palm(52,735,0.93,0.18);
    palm(255,730,0.53,0.04);
    palm(1490,745,-0.75,0.19);
    palm(1640,690,-1.2,0.10);
    polygon([0,630, 400,715, 643,900, 0,900], ink);
    polygon([1600,640, 1190,744, 905,900, 1600,900], ink);
    box(0, 630, 1600, 270, gradient(630, 900, ["#100d2200","#100d22ea"]));
}(document.getElementById("coast").getContext("2d")));
