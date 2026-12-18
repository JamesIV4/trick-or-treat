// Web build only: tools/build_web.ps1 puts this in the page's head. It does nothing unless the
// address asks, so players never run it:
//   ?dpr=2      a trial: draw the canvas at that pixel ratio instead of the screen's own (an iPhone's
//               is 3) and let the browser scale it up. For finding out on a phone what the full-size
//               passes cost; the 3D resolution scale in Options does not touch them.
//   ?probe=1    times every frame for the scene probe (game/scripts/mobile_probe.gd): how long the
//               frame's code ran, and how much of that was spent waiting on the browser's GPU process.
//               A WebGL question (getParameter, checkFramebufferStatus) is answered only when every
//               drawing command sent before it has run, and the engine asks one as it hands over each
//               frame, so that wait is the browser working through the frame's drawing commands. It
//               need not include the graphics chip finishing the pixels: that shows as the rest of the
//               time between frames, when the browser is not ready for another frame.
(function () {
	'use strict';
	var query = window.location.search;
	var trial = /[?&]dpr=([0-9.]+)/.exec(query);
	if (trial) {
		var own = window.devicePixelRatio || 1;
		var ratio = Math.max(1, Math.min(own, parseFloat(trial[1]) || own));
		try {
			Object.defineProperty(window, 'devicePixelRatio', { get: function () { return ratio; }, configurable: true });
		} catch (e) { /* the screen's own ratio stays */ }
	}
	var proto = window.WebGL2RenderingContext && window.WebGL2RenderingContext.prototype;
	if (!/[?&]probe/.test(query) || !proto) {
		return;
	}
	var code = [], wait = [], gap = [], inFrame = false, waited = 0, last = 0;
	['getParameter', 'checkFramebufferStatus'].forEach(function (name) {
		var real = proto[name];
		proto[name] = function () {
			if (!inFrame) {
				return real.apply(this, arguments);
			}
			var began = performance.now();
			var answer = real.apply(this, arguments);
			waited += performance.now() - began;
			return answer;
		};
	});
	var request = window.requestAnimationFrame.bind(window);
	window.requestAnimationFrame = function (callback) {
		return request(function (time) {
			inFrame = true;
			waited = 0;
			var began = performance.now();
			if (last && gap.length < 4000) {
				gap.push(began - last);
			}
			last = began;
			try {
				return callback(time);
			} finally {
				inFrame = false;
				if (code.length < 4000) {
					code.push(performance.now() - began);
					wait.push(waited);
				}
			}
		});
	};
	function median(list) {
		if (!list.length) {
			return 0;
		}
		list.sort(function (a, b) { return a - b; });
		return list[list.length >> 1];
	}
	// "code,wait,frames,gap" since the last call: medians in milliseconds of the time inside the frame's
	// code, the part of that spent waiting, and the time from one frame's start to the next.
	window.totProbe = {
		take: function () {
			var answer = median(code).toFixed(2) + ',' + median(wait).toFixed(2) + ',' + code.length + ',' + median(gap).toFixed(2);
			code = [];
			wait = [];
			gap = [];
			return answer;
		}
	};
})();
