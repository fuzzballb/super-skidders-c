// Runs inside the web game (headless Chrome). Collects everything the C version
// needs: geometry, textures, the final GLSL of every shader, and track data.
window.EXPORT = (() => {
    const gl = renderer.getContext(), props = renderer.properties;
    // ── blobs, deduplicated by content and sent to node as they are found
    const blobIds = new Map();
    let nBlob = 0, sending = [];
    const hash = (b) => {
        let a = 0xdeadbeef ^ b.length, c = 0x41c6ce57;
        const n = b.length >> 2, w = b.byteOffset % 4 ? null : new Uint32Array(b.buffer, b.byteOffset, n);
        if (w) for (let i = 0; i < n; i++) { a = Math.imul(a ^ w[i], 2654435761); a ^= a >>> 15; c = Math.imul(c ^ w[i], 1597334677); c ^= c >>> 13; }
        for (let i = w ? n * 4 : 0; i < b.length; i++) { a = Math.imul(a ^ b[i], 2654435761); a ^= a >>> 15; c = Math.imul(c ^ b[i], 1597334677); c ^= c >>> 13; }
        return b.length + ":" + (a >>> 0) + ":" + (c >>> 0);
    };
    const bytes = (t) => new Uint8Array(t.buffer, t.byteOffset, t.byteLength);
    // filter: 1..16 = difference to n bytes back, 100+n = split n-byte values into planes, then differences
    function blob(t, filter = 0) {
        let b = bytes(t);
        if (b.byteOffset % 4) b = b.slice();
        const k = hash(b) + ":" + filter;
        if (blobIds.has(k)) return blobIds.get(k);
        const id = nBlob++;
        blobIds.set(k, id);
        sending.push(fetch(`/__blob?id=${id}&f=${filter}`, { method: "POST", body: b.slice() }));
        return id;
    }
    const flush = async () => { const s = sending; sending = []; await Promise.all(s); };
    const strBlob = (s) => blob(new TextEncoder().encode(s));

    // ── meta writer
    class W {
        constructor() { this.a = new Uint8Array(1 << 20); this.n = 0; this.v = new DataView(this.a.buffer); }
        room(k) { if (this.n + k > this.a.length) { const o = this.a; this.a = new Uint8Array(o.length * 2 + k); this.a.set(o); this.v = new DataView(this.a.buffer); } }
        u(x) { this.room(4); this.v.setInt32(this.n, x | 0, true); this.n += 4; }
        f(...l) { for (const x of l) { this.room(4); this.v.setFloat32(this.n, x, true); this.n += 4; } }
        s(t) { const b = new TextEncoder().encode(t); this.u(b.length); this.room(b.length); this.a.set(b, this.n); this.n += b.length; }
        get out() { return this.a.subarray(0, this.n); }
    }
    const table = () => { const list = [], ids = new Map(); return { list, add(w) { const k = hash(w.out.slice()); if (!ids.has(k)) { ids.set(k, list.length); list.push(w); } return ids.get(k); } }; };
    const texT = table(), geoT = table(), progT = table();

    // ── textures: 1 sRGB8A8, 2 RGBA8, 3 RGBA16F, 4 R16F, 5 RGBA32F, 6 R8
    const texIds = new Map();
    const half = (f) => { const o = new Uint16Array(f.length); for (let i = 0; i < f.length; i++) o[i] = THREE.DataUtils.toHalfFloat(Math.max(-65504, Math.min(65504, f[i]))); return o; };
    function tex(t) {
        if (!t) return -1;
        const key = t.uuid + ":" + t.version;
        if (texIds.has(key)) return texIds.get(key);
        let w, h, layers = 0, fmt, data, filt = 0;
        const im = t.image;
        if (t.isRenderTargetTexture) {
            w = im.width; h = im.height; fmt = 3;
            const fb = gl.createFramebuffer(), px = new Float32Array(w * h * 4), was = gl.getParameter(gl.READ_FRAMEBUFFER_BINDING);
            gl.bindFramebuffer(gl.READ_FRAMEBUFFER, fb);
            gl.framebufferTexture2D(gl.READ_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, props.get(t).__webglTexture, 0);
            gl.readPixels(0, 0, w, h, gl.RGBA, gl.FLOAT, px);
            gl.bindFramebuffer(gl.READ_FRAMEBUFFER, was);
            gl.deleteFramebuffer(fb);
            data = half(px); filt = 108;
        } else if (im && im.data) {
            w = im.width; h = im.height; layers = t.isDataArrayTexture ? im.depth : 0; data = im.data;
            const red = t.format === THREE.RedFormat;
            fmt = t.type === THREE.HalfFloatType ? (red ? 4 : 3) : t.type === THREE.FloatType ? 5 : red ? 6 : t.colorSpace === "srgb" ? 1 : 2;
            filt = { 1: 4, 2: 4, 3: 108, 4: 102, 5: 116, 6: 1 }[fmt];
            if (data instanceof Uint8ClampedArray) data = new Uint8Array(data.buffer, data.byteOffset, data.length);
            if (t.flipY) { const q = data.length / h, o = new data.constructor(data.length); for (let y = 0; y < h; y++) o.set(data.subarray(y * q, y * q + q), (h - 1 - y) * q); data = o; }
        } else {
            w = im.width; h = im.height; fmt = t.colorSpace === "srgb" ? 1 : 2; filt = 4;
            const d = im.getContext("2d").getImageData(0, 0, w, h).data, q = w * 4;
            data = new Uint8Array(d.length);
            for (let y = 0; y < h; y++) data.set(d.subarray(y * q, y * q + q), (t.flipY ? h - 1 - y : y) * q);
        }
        const o = new W(), wr = (x) => (x === THREE.RepeatWrapping ? 0 : x === THREE.MirroredRepeatWrapping ? 2 : 1);
        const mip = t.generateMipmaps && t.minFilter !== THREE.LinearFilter && t.minFilter !== THREE.NearestFilter;
        for (const x of [w, h, layers, fmt, wr(t.wrapS), wr(t.wrapT), t.magFilter === THREE.NearestFilter ? 1 : 0, t.minFilter === THREE.NearestFilter ? 1 : 0, mip ? 1 : 0, t.anisotropy | 0, blob(data, filt)]) o.u(x);
        const id = texT.add(o);
        texIds.set(key, id);
        return id;
    }

    // ── geometry
    const GLT = new Map([[Float32Array, 0x1406], [Uint32Array, 0x1405], [Uint16Array, 0x1403], [Uint8Array, 0x1401], [Int8Array, 0x1400], [Int16Array, 0x1402]]);
    function geo(g, idx2, start = 0, count = Infinity) {
        const o = new W(), names = Object.keys(g.attributes);
        o.u(names.length);
        for (const n of names) {
            const a = g.attributes[n];
            if (a.isInterleavedBufferAttribute) throw Error("interleaved " + n);
            o.s(n);
            for (const x of [a.itemSize, GLT.get(a.array.constructor), a.normalized ? 1 : 0, a.isInstancedBufferAttribute ? 1 : 0, a.count, blob(a.array, 100 + a.itemSize * a.array.BYTES_PER_ELEMENT)]) o.u(x);
        }
        const ix = (a) => {
            if (!a) return [0, 0, 0].forEach((x) => o.u(x));
            const s = a.array.subarray(start, Math.min(a.count, start + count));
            o.u(GLT.get(a.array.constructor)); o.u(s.length); o.u(blob(s, 100 + s.BYTES_PER_ELEMENT));
        };
        ix(g.index); ix(idx2);
        if (!g.boundingSphere) g.computeBoundingSphere();
        const b = g.boundingSphere;
        o.f(b.center.x, b.center.y, b.center.z, Number.isFinite(b.radius) ? b.radius : 1e9);
        return geoT.add(o);
    }

    // ── materials: programs per light setup, and the uniforms three.js set
    const SKIP = /^(modelMatrix|modelViewMatrix|projectionMatrix|viewMatrix|normalMatrix|cameraPosition|isOrthographic|receiveShadow|fogColor|fogDensity|fogNear|fogFar|ambientLightColor|lightProbe|directional|spot|point|hemi|rectArea|logDepth|uTime|uCarPos|uFocus|uSee|uLod|time|envMap$|instance|morph|bone|toneMapping)/;
    const mats = [], matIds = new Map();
    let slot = 0, scope = "", on = false;
    const depthProgs = new Map();
    const progOf = (p) => { const o = new W(), [a, b] = gl.getAttachedShaders(p).map((s) => s.__src), v = /gl_Position/.test(a) ? a : b, f = v === a ? b : a; o.u(strBlob(v)); o.u(strBlob(f)); return progT.add(o); };
    const matKey = (m, ob) => m.uuid + "|" + (ob.isInstancedMesh ? 1 : 0) + (ob.instanceColor ? 1 : 0) + "|" + scope;
    function matRec(m, ob) {
        const k = matKey(m, ob);
        if (!matIds.has(k)) {
            matIds.set(k, mats.length);
            mats.push({ m, uni: new Map(), samp: new Map(), prog: Array(10).fill(-1), done: new Set(),
                st: [m.transparent, m.depthWrite, m.depthTest, m.side, m.blending === THREE.AdditiveBlending ? 2 : m.blending === THREE.CustomBlending ? 3 : m.transparent ? 1 : 0, m.shadowSide ?? { [THREE.FrontSide]: THREE.BackSide, [THREE.BackSide]: THREE.FrontSide, [THREE.DoubleSide]: THREE.DoubleSide }[m.side], m.forceSinglePass ? 1 : 0],
                f: [m.polygonOffset ? m.polygonOffsetFactor : 0, m.polygonOffset ? m.polygonOffsetUnits : 0, m.alphaTest || 0, ...(m.color ? m.color.toArray() : [1, 1, 1]), ...(m.emissive ? m.emissive.toArray() : [0, 0, 0]), m.emissiveIntensity ?? 0, m.opacity ?? 1], map: m.map ? tex(m.map) : -1 });
        }
        return matIds.get(k);
    }
    const PER = new Map([[gl.FLOAT, 1], [gl.FLOAT_VEC2, 2], [gl.FLOAT_VEC3, 3], [gl.FLOAT_VEC4, 4], [gl.FLOAT_MAT3, 9], [gl.FLOAT_MAT4, 16], [gl.INT, 1], [gl.BOOL, 1], [gl.INT_VEC2, 2]]);
    const uniCache = new Map();
    function capture(m, ob) {
        const r = mats[matRec(m, ob)];
        if (r.done.has(slot)) return;
        r.done.add(slot);
        const p = gl.getParameter(gl.CURRENT_PROGRAM);
        r.prog[slot] = progOf(p);
        if (!uniCache.has(p)) {
            const l = [], n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS);
            for (let i = 0; i < n; i++) {
                const a = gl.getActiveUniform(p, i), base = a.name.replace(/\[0\]$/, "");
                if (SKIP.test(base)) continue;
                l.push({ base, type: a.type, size: a.size, locs: Array.from({ length: a.size }, (_, k) => gl.getUniformLocation(p, a.size > 1 ? `${base}[${k}]` : a.name)) });
            }
            uniCache.set(p, l);
        }
        const mp = props.get(m).uniforms || m.uniforms || {};
        for (const u of uniCache.get(p)) {
            if (r.uni.has(u.base) || r.samp.has(u.base)) continue;
            const per = PER.get(u.type);
            if (!per) {
                let t = mp[u.base]?.value;
                if (Array.isArray(t)) t = t[0];
                const live = /^(tSkid|tTrack|tHeight|tD|tB|tA)$/.test(u.base) || !t || t.isDepthTexture;
                r.samp.set(u.base, live ? -1 : tex(t));
                continue;
            }
            const d = new Float32Array(per * u.size);
            u.locs.forEach((L, k) => { const v = gl.getUniform(p, L); d.set(typeof v === "number" || typeof v === "boolean" ? [+v] : v, k * per); });
            r.uni.set(u.base, { type: u.type, size: u.size, d });
        }
    }
    const draw0 = renderer.renderBufferDirect;
    renderer.renderBufferDirect = function (camera, sc, g, m, ob, group) {
        draw0.apply(this, arguments);
        if (!on) return;
        if (m.isMeshDepthMaterial) {
            const k = (m.alphaTest > 0 && m.map ? 1 : 0) + (ob.isInstancedMesh ? 2 : 0);
            if (!depthProgs.has(k)) depthProgs.set(k, progOf(gl.getParameter(gl.CURRENT_PROGRAM)));
        } else capture(m, ob);
    };

    // ── node trees
    function tree(root, tagOf = () => "", rel = false) {
        const o = [], w = new W();
        const walk = (n, parent) => {
            if (n.isLight || n.isCamera || (!n.isMesh && !n.children.length && !tagOf(n))) return;
            n.updateMatrix();
            const list = n.isMesh && Array.isArray(n.material) ? n.geometry.groups : [null];
            let me = -1;
            list.forEach((gr, gi) => {
                const id = o.length, m = n.isMesh ? (gr ? n.material[gr.materialIndex] : n.material) : null;
                if (gi === 0) me = id;
                o.push({ n, parent: gi ? me : parent, tag: tagOf(n) || "", m, gr });
            });
            for (const c of n.children) walk(c, me);
        };
        walk(root, -1);
        w.u(o.length);
        for (const { n, parent, tag, m, gr } of o) {
            w.u(parent); w.s(tag);
            w.f(...(gr && gr !== n.geometry.groups[0] ? new THREE.Matrix4().elements : n.matrix.elements));
            w.f(n.position.x, n.position.y, n.position.z);
            w.u((n.castShadow ? 1 : 0) | (n.receiveShadow ? 2 : 0) | (n.frustumCulled ? 4 : 0) | (n.userData.trunk ? 8 : 0));
            w.f(n.renderOrder);
            w.u(m ? geo(n.geometry, n.userData.index?.[1], gr ? gr.start : 0, gr ? gr.count : Infinity) : -1);
            w.u(m ? matRec(m, n) : -1);
            const inst = n.isInstancedMesh, cnt = inst ? n.userData.full || n.instanceMatrix.count : 0;
            w.u(cnt);
            w.u(inst ? blob(n.instanceMatrix.array, 164) : -1);
            w.u(inst && n.instanceColor ? blob(n.instanceColor.array, 112) : -1);
            const c = inst && n.farCounts ? n.farCounts : [cnt, cnt, cnt, cnt, cnt];
            for (let i = 0; i < 5; i++) w.u(c[i]);
            let s = [0, 0, 0, -1];
            if (inst) { if (!n.boundingSphere) n.computeBoundingSphere(); const b = n.boundingSphere; s = [b.center.x, b.center.y, b.center.z, b.radius]; }
            w.f(...s);
        }
        return w;
    }

    // ── what goes in
    const out = [], add = (kind, name, w) => out.push([kind, name, w]);
    const arr = (name, a, filter = 0) => { const w = new W(), t = a instanceof Float32Array ? a : Float64Array.from(a); w.u(t instanceof Float32Array ? 4 : 8); w.u(t.length); w.u(blob(t, filter)); add(2, name, w); };
    const show1 = (o) => { const undo = []; o.traverse((q) => { undo.push([q, q.visible, q.frustumCulled]); q.visible = true; q.frustumCulled = false; }); return () => undo.forEach(([q, v, f]) => { q.visible = v; q.frustumCulled = f; }); };
    const cars = [], vans = [];
    function modelTags(mo) {
        const t = new Map([[mo.root, "root"], [mo.tilt, "tilt"], [mo.body, "body"]]);
        mo.wheels.forEach((w, i) => { t.set(w.hub, "hub" + i); t.set(w.spin, "spin" + i); });
        (mo.beacons || []).forEach((b, i) => { t.set(b.mesh, "bea" + i); t.set(b.pool, "pool" + i); });
        if (mo.wreck) t.set(mo.wreck.hulk, "hulk");
        mo.root.traverse((q) => { if (q.isMesh && q.material === mo.tailM) t.set(q, "tail"); if (q.isMesh && mo.headM && q.material === mo.headM) t.set(q, "head"); });
        return (n) => t.get(n);
    }
    // draws one frame of a scene with everything in view, so every shader gets used
    function shoot(sc, camera, extra = []) {
        const undo = show1(sc);
        on = true;
        renderFrame(sc, camera);
        on = false;
        undo();
    }
    function weaponsAndCaravans(w) { weaponsOn = w; caravansOn = true; }

    return {
        async models() {
            // every car, with its wreck and its caravan
            weaponsAndCaravans(true);
            buildWeapons();
            CAR_TYPES.forEach((t, i) => cars.push({ who: "car" + i, t, mo: getModel(t.shape, t.colors, t.num, t.num ?? 5) }));
            AI_POOL.forEach((t, i) => cars.push({ who: "ai" + i, t, mo: getModel(t.shape, t.colors, t.num, t.num + 1) }));
            for (const c of cars) {
                c.mo.wreck ||= buildWreck(c.mo);
                c.van = buildVan(c.t.colors, c.t.num ?? VAN_NUM[c.t.shape] ?? 9);
                c.van.wreck = buildWreck(c.van);
            }
        },
        // capture car and weapon shaders in the current light setup (slot)
        async shootModels(s, sc = scene, camera = cam) {
            slot = s; scope = "";
            const grp = new THREE.Group();
            for (const c of cars) for (const m of [c.mo, c.van]) { const back = m.root.parent; m.back = back; grp.add(m.root); for (const p of m.wreck.pieces) grp.add(p.g); }
            grp.position.y = 5;
            grp.add(WG.group);
            // only the models here: level things are captured with their level
            const hid = [];
            for (const o of sc.children) if (!o.isLight && o.visible && !(sc !== scene)) { hid.push(o); }
            hid.forEach((o) => sc.remove(o));
            sc.add(grp);
            for (const c of cars) for (const b of c.mo.beacons || []) b.pool.material.opacity = 0.5;
            shoot(sc, camera);
            sc.remove(grp);
            for (const c of cars) for (const m of [c.mo, c.van]) if (m.back) m.back.add(m.root);
            hid.forEach((o) => sc.add(o));
            scene.add(WG.group);
        },
        async exportModels() {
            scope = "";
            const model = (name, mo, num) => {
                mo.root.position.set(0, 0, 0); mo.root.rotation.set(0, 0, 0); mo.tilt.rotation.set(0, 0, 0); mo.body.rotation.set(0, 0, 0); mo.body.position.set(0, 0, 0);
                for (const w of mo.wheels) { w.hub.rotation.set(0, 0, 0); w.hub.position.y = w.base; w.spin.rotation.set(0, 0, 0); }
                add(1, name, tree(mo.root, modelTags(mo)));
                mo.wreck.pieces.forEach((p, i) => add(1, `${name}.piece${i}`, tree(p.g)));
                arr(name + ".info", [mo.r ?? 0.33, ...(mo.lamp || [2, 0.6, 0.5]), ...(mo.eye || [0.28, 1.12]), mo.tall || 0, (mo.beacons || []).length, mo.wreck.pieces.length, num ?? 0, mo.wheels.length, ...mo.wreck.pieces.flatMap((p) => [p.at.x, p.at.y, p.at.z, p.r])]);
            };
            for (const c of cars) { model(c.who, c.mo, c.t.num); await flush(); model(c.who + ".van", c.van, 0); await flush(); }
            for (const k of ["front", "homing", "orbit"]) add(1, "shot." + k, tree(WG.missiles[k][0], (n) => (n.parent === WG.missiles[k][0] && n === n.parent.children.at(-1) ? "flame" : "")));
            add(1, "mine", tree(WG.mines[0], (n) => (n.material === WG.lamp ? "lamp" : "")));
        },
        async level(i, s) {
            // s: 0 lite, 1 lite + weapons, 2 full, 3 full + weapons; +4 on tracks with headlights
            slot = s + (currentLevel.look.lights ? 4 : 0); scope = "L" + i;
            for (const mo of raceModels) scene.remove(mo.model.root);
            const g = WG.group.parent; WG.group.removeFromParent();
            shoot(scene, cam);
            if (g) g.add(WG.group);
            for (const mo of raceModels) scene.add(mo.model.root);
            on = true; addSkid([10, 10], [11, 11], 0.5); flushSkids(false); on = false;
        },
        exportLevel(i, far) {
            scope = "L" + i;
            const P = `L${i}.`, L = currentLevel.look;
            natureGroup.traverse((m) => { if (m.isInstancedMesh) { const k = m.material.uuid + Array.from(m.instanceMatrix.array.subarray(12, 15)).join(); m.farCounts = far.map((f) => f.get(k) || 0); if (m.parent !== natureGroup || !m.farCounts.some((c) => c !== m.farCounts[0])) m.farCounts = null; } });
            const cellTag = new Map();
            treeCells.forEach((c) => { cellTag.set(c.near, "near"); cellTag.set(c.low, "low"); cellTag.set(c.far, "far"); });
            add(1, P + "nature", tree(natureGroup, (n) => cellTag.get(n) || (n.userData.full ? "leaf" : "")));
            arr(P + "cells", treeCells.flatMap((c) => [c.x, c.z]));
            const lamps = new Map(gantryLamps.map((l) => [l.m, (l.red ? "red" : "green") + l.i]));
            add(1, P + "side", tree(sideGroup, (n) => (n === flagMesh ? "flags" : n.isMesh ? lamps.get(n.material) : "") || ""));
            const wagons = new Map(trainCars.map((g, k) => [g, "wagon"]));
            add(1, P + "bridges", tree(bridgeGroup, (n) => wagons.get(n) || (n === trainWheels ? "wheels" : n.isMesh && BM.fade && BM.fade.includes(n.material) ? "fade" : "")));
            const outer = new THREE.Group();
            const kids = [...terrGroup.children];
            kids.slice(100).forEach((m) => outer.add(m));
            add(1, P + "outer", tree(outer, (n) => (n === waterMesh ? "water" : "")));
            kids.slice(100).forEach((m) => terrGroup.add(m));
            for (const [n, o] of [["terrain", terrGroup.children[0]], ["grass", grassMesh], ["sky", sky], ["fx", fx.mesh], ["skid", skidMesh]]) { const w = new W(); w.u(matRec(o.material, o)); w.u(n === "terrain" ? -1 : geo(o.geometry)); add(3, P + n, w); }
            { const w = new W(); w.u(tex(scene.environment)); add(4, P + "env", w); }
            arr(P + "path", racePath.flat()); arr(P + "pathN", pathN.flat()); arr(P + "pathT", pathT.flat());
            arr(P + "curv", pathCurv); arr(P + "kerb", pathKerb); arr(P + "elev", pathElev); arr(P + "line", raceLine); arr(P + "speed", lineSpeed); arr(P + "deck", deckAt);
            arr(P + "height", hGrid, 104);
            arr(P + "bridge", bridges.flatMap((b) => [b.c, b.half, b.low, b.a, b.b])); arr(P + "ramps", ramps);
            arr(P + "rail", rail ? [rail.x, rail.z, rail.jump, rail.y0, rail.y1, ...(trainWheels ? trainWheels.userData.at : [0, 0])] : []);
            arr(P + "gates", checkpoints.flatMap((c) => [c.idx, c.col, c.row, c.nx, c.ny, c.dPos, c.dNeg])); arr(P + "flags", flagIdx);
            const v = (u) => u.value.toArray();
            arr(P + "look", [...v(skyU.sunDir), ...L.sun, L.sunI, ...L.zenith, ...L.horizon, L.cloud, ...scene.fog.color.toArray(), scene.fog.density, scene.environmentIntensity, L.lights ? 1 : 0, L.wet ? 1 : 0, L.expo || 1, ...L.dust, halfW, wallDist, pathStep, trackLen, currentLevel.laps, currentLevel.aiSpeed, currentLevel.gripMul, terrU.uWaterY.value]);
            const w = new W(); w.s(currentLevel.name); w.s(currentLevel.desc); add(5, P + "text", w);
            // numbers to check the C version's own maths against
            const o = { pi: 0 }, chk = [];
            for (let k = 0; k < 400; k++) { const x = 5 + (k * 37.77) % 190, y = 5 + (k * 71.31) % 190; o.pi = nearestRacePathIdxTo(x, y); chk.push(x, y, o.pi, groundDist(x, y), roadDist(x, y), rawHeight(x, y), getTerrainHeight(x, y, o), ...Object.values(roadInfo(x, y)).slice(0, 3)); }
            arr(P + "check", chk);
        },
        farCounts() { const m = new Map(); natureGroup.children.forEach((q) => q.isInstancedMesh && m.set(q.material.uuid + Array.from(q.instanceMatrix.array.subarray(12, 15)).join(), q.count)); return m; },
        exportShowroom() {
            scope = "show";
            const kids = new THREE.Group();
            const own = show.scene.children.filter((o) => o.isMesh);
            own.forEach((o) => kids.add(o));
            add(1, "showroom", tree(kids));
            own.forEach((o) => show.scene.add(o));
            const w = new W(); w.u(tex(show.scene.environment)); add(4, "showroom.env", w);
        },
        shootShowroom(s) { slot = s; scope = "show"; const m = show.model.root; show.scene.remove(m); shoot(show.scene, show.cam); show.scene.add(m); },
        post() { for (const [n, m] of Object.entries({ ao: aoMat, aoblur: aoBlur, down: downMat, up: upMat, final: finalMat })) { const w = new W(); let id = -1; for (const [k, v] of matIds) if (k.startsWith(m.uuid)) id = v; w.u(id); w.u(-1); add(3, "post." + n, w); } },
        fonts() {
            const chars = [...Array.from({ length: 95 }, (_, i) => String.fromCharCode(32 + i)), "←", "→", "↑", "↓", "◀", "▶"];
            for (const [k, font] of [["500", "500"], ["600", "600"], ["700i", "italic 700"]]) for (const px of [20, 30, 46, 76, 128, 200]) {
                if (px === 200 && k !== "700i") continue;
                const cv = document.createElement("canvas"), g = cv.getContext("2d", { willReadFrequently: true }), pad = 3 + Math.ceil(px * 0.03), f = `${font} ${px}px "Barlow Condensed", "Segoe UI Symbol", sans-serif`;
                g.font = f;
                const W0 = px > 100 ? 2048 : 1024, A = Math.ceil(px * 1.02), D = Math.ceil(px * 0.3), H = A + D + pad * 2, m = [];
                let x = 0, y = 0;
                for (const c of chars) { const q = g.measureText(c), l = Math.ceil(Math.max(0, q.actualBoundingBoxLeft)) + pad, w = l + Math.ceil(q.actualBoundingBoxRight) + pad; if (x + w > W0) { x = 0; y += H; } m.push([c.codePointAt(0), x, y, w, H, -l, -(A + pad), q.width]); x += w; }
                cv.width = W0; cv.height = y + H;
                g.font = f; g.fillStyle = "#fff"; g.textBaseline = "alphabetic";
                m.forEach((q, i) => g.fillText(chars[i], q[1] - q[5], q[2] - q[6]));
                const d = g.getImageData(0, 0, W0, cv.height).data, r = new Uint8Array(W0 * cv.height);
                for (let i = 0; i < r.length; i++) r[i] = d[i * 4 + 3];
                const o = new W();
                for (const q of [W0, cv.height, 0, 6, 1, 1, 0, 0, 1, 1, blob(r, 1)]) o.u(q);
                const w = new W(); w.u(texT.add(o)); add(4, `font.${k}.${px}`, w);
                arr(`font.${k}.${px}.m`, m.flat());
            }
        },
        data() {
            const c = (h) => new THREE.Color(h);
            const w = new W();
            w.u(CAR_TYPES.length);
            for (const t of CAR_TYPES) { w.s(t.name); w.s(t.desc); w.s(typeof t.shape === "string" ? t.shape : "custom"); w.s(t.colors.top); w.u(t.cylinders); const s = t.stats; w.f(s.maxSpeed, s.accel, s.brake, s.turnSpeed, s.grip); }
            w.u(AI_POOL.length);
            for (const t of AI_POOL) { w.s(t.name); w.s(t.shape); w.s(t.colors.top); }
            add(5, "cars", w);
        },
        async finish() {
            const m = new W();
            m.u(0x434b5353);
            for (const T of [texT, geoT, progT]) { m.u(T.list.length); for (const w of T.list) { m.room(w.n); m.a.set(w.out, m.n); m.n += w.n; } }
            m.u(mats.length);
            for (const r of mats) {
                m.s(r.m.type);
                for (const x of r.st) m.u(+x);
                m.f(...r.f); m.u(r.map);
                r.prog.forEach((p) => m.u(p));
                m.u(r.uni.size);
                for (const [n, u] of r.uni) { m.s(n); m.u(u.type); m.u(u.size); m.u(u.d.length); m.f(...u.d); }
                m.u(r.samp.size);
                for (const [n, t] of r.samp) { m.s(n); m.u(t); }
            }
            for (let k = 0; k < 4; k++) m.u(depthProgs.has(k) ? depthProgs.get(k) : -1);
            m.u(out.length);
            for (const [k, n, w] of out) { m.u(k); m.s(n); m.u(w.n); m.room(w.n); m.a.set(w.out, m.n); m.n += w.n; }
            const id = blob(m.out.slice());
            await flush();
            return JSON.stringify({ meta: id, blobs: nBlob, tex: texT.list.length, geo: geoT.list.length, prog: progT.list.length, mats: mats.length, noProg: mats.filter((r) => r.prog.every((p) => p < 0)).map((r) => r.m.type).join(), entries: out.length, metaBytes: m.n, depth: [...depthProgs.keys()].join() });
        },
        flush,
    };
})();
