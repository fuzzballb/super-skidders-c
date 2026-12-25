// Runs without showing the window: SKID_TEST is a list of commands, one after another.
//   level N mode | step SECONDS | shot FILE | state S | set NAME VALUE | bench SECONDS | key K
static double tnow_dt = 1 / 60.0;
static int dcmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static GLuint tq[8][8]; static double gpuMs[8]; static int gpuN;
static void gpu_mark(int part) {
    static int cur = -1, fr;
    if (!gpuOn) { if (cur >= 0) glEndQuery(GL_TIME_ELAPSED); cur = -1; return; }
    if (cur >= 0) glEndQuery(GL_TIME_ELAPSED);
    if (!tq[0][0]) glGenQueries(64, &tq[0][0]);
    cur = part;
    if (part >= 0) { glBeginQuery(GL_TIME_ELAPSED, tq[fr & 7][part]); return; }
    fr++;
    if (++gpuN <= 8) return;
    for (int i = 0; i < 6; i++) { uint64_t t = 0; glGetQueryObjectui64v(tq[fr & 7][i], GL_QUERY_RESULT, &t); gpuMs[i] += t / 1e6; }
}
static int run_test(void) {
    char *s = _strdup(getenv("SKID_TEST"));
    ui_init(); make_icons(); snd_init(); render_init();
    set_quality(getenv("SKID_Q") ? atoi(getenv("SKID_Q")) : 0);
    qPref = qIdx;
    for (char *c = strtok(s, ";"); c; c = strtok(0, ";")) {
        char a[200] = "", b[200] = "";
        double v = 0;
        while (*c == ' ') c++;
        if (sscanf(c, "level %lf %199s", &v, a) >= 1) {
            if (!strcmp(a, "demo")) queue_load((int)v - 1, true); else start_level((int)v - 1, M_QUICK);
            while (gameState == S_LOADING) frame(tnow_dt);
            // every run starts exactly the same
            rnd_state = 12345; G.time = 0; cs.tvKind = 0; clock_fake = 1e6; reset_race(); if (!strcmp(a, "demo")) countdown.active = false; train.at = train.at; clock_skew = 1e6 - real_ms(); clock_fake = -1; view_cut();
        } else if (sscanf(c, "step %lf", &v) == 1) { clock_fake = floor(now_ms() / 1000 + 0.5) * 1000; for (int i = 0; i < v * 60; i++) { clock_fake += 1000 * tnow_dt; frame(tnow_dt); if (i % 4 == 0) glFinish(); } clock_skew = clock_fake - real_ms(); clock_fake = -1; }
        else if (sscanf(c, "skip %lf", &v) == 1) { clock_fake = floor(now_ms() / 1000 + 0.5) * 1000; for (int i = 0; i < v * 60 && gameState == S_RACING; i++) { clock_fake += 1000 * tnow_dt; simulate(tnow_dt); } clock_skew = clock_fake - real_ms(); clock_fake = -1; view_cut(); }
        else if (sscanf(c, "real %lf", &v) == 1) { double e = now_ms() + v * 1000, l = now_ms(); while (now_ms() < e) { double t = now_ms(); frame((t - l) / 1000); l = t; SwapBuffers(dc); } }
        else if (sscanf(c, "shot %199s", a) == 1) { frame(0); screenshot(a); }
        else if (sscanf(c, "same %199s", a) == 1) {
            // one moment drawn twice: only the copies in view, and all of them
            static u8 *im[3];
            char fn[260];
            frame(0);
            for (int k = 0; k < 3; k++) { crowdAll = k == 1; frame(0); if (getenv("SKID_SAME")) { sprintf(fn, "%s_%d.bmp", getenv("SKID_SAME"), k); screenshot(fn); } if (!im[k]) im[k] = xalloc(winW * winH * 4); glReadPixels(0, 0, winW, winH, GL_RGBA, GL_UNSIGNED_BYTE, im[k]); logf_("%s: %dk triangles, %d draws", a, stat.tris / 1000, stat.draws); }
            crowdAll = false;
            for (int k = 1; k < 3; k++) {
                int worst = 0, n = 0;
                for (int i = 0; i < winW * winH * 4; i++) { int e = abs(im[0][i] - im[k][i]); worst = MAXV(worst, e); n += e > 1; }
                logf_("   %s: biggest difference %d of 255, values off by more than 1: %d", k == 1 ? "all copies" : "same again", worst, n);
            }
        } else if (sscanf(c, "key %lf", &v) == 1) ui_key((int)v);
        else if (sscanf(c, "state %lf", &v) == 1) gameState = (int)v;
        else if (sscanf(c, "set %199s %lf", a, &v) == 2) {
            if (!strcmp(a, "champ")) { raceMode = M_CHAMP; champ.raceIdx = (int)v; } else if (!strcmp(a, "cam")) { camMode = (int)v; view_cut(); } else if (!strcmp(a, "weapons")) opt.weapons = v != 0; else if (!strcmp(a, "caravans")) opt.caravans = v != 0; else if (!strcmp(a, "car")) ui.car = (int)v; else if (!strcmp(a, "track")) ui.track = (int)v; else if (!strcmp(a, "auto")) autopilot = v != 0; else if (!strcmp(a, "idx")) ui.idx = (int)v; else if (!strcmp(a, "gas")) in.up = v != 0; else if (!strcmp(a, "quality")) { set_quality((int)v); apply_aniso(); } else if (!strcmp(a, "steady")) { steadyLock = v >= 0; steady_set((int)MAXV(0, v)); }
        } else if (sscanf(c, "bench %lf", &v) == 1) {
            // real time, as fast as the screen or the chip allows
            static double ms[40000];
            int n = 0, late = 0;
            ShowWindow(win, SW_SHOWNOACTIVATE);
            for (int i = 0; i < 30; i++) { frame(tnow_dt); SwapBuffers(dc); }
            double t0 = now_ms(), l = t0, cpu = 0, worst = 0;
            gpuOn = true; memset(gpuMs, 0, sizeof gpuMs); gpuN = 0;
            while (now_ms() - t0 < v * 1000 && n < COUNT(ms)) { MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); double t = now_ms(); frame((t - l) / 1000); l = t; cpu += now_ms() - t; SwapBuffers(dc); ms[n++] = now_ms() - t; }
            double sum = 0;
            gpuOn = false;
            for (int i = 0; i < n; i++) { sum += ms[i]; worst = MAXV(worst, ms[i]); if (ms[i] > 21.5) late++; }
            logf_("bench track %d: %.1f fps, %.1f%% late, worst %.1f ms, our own work %.2f ms a picture, %dk triangles, %d draws, scale step %d, %dx%d", level + 1, n * 1000 / sum, late * 100.0 / n, worst, cpu / n, stat.tris / 1000, stat.draws, steady.i, mainT.w, mainT.h);
            qsort(ms, n, sizeof *ms, dcmp);
            logf_("   typical %.1f ms, slowest 5%% over %.1f, slowest 1%% over %.1f; chip: shadows %.2f, scenery %.2f, ground %.2f, sky+see-through %.2f, finishing %.2f, interface %.2f ms", ms[n / 2], ms[n * 95 / 100], ms[n * 99 / 100], gpuMs[0] / (gpuN - 8), gpuMs[1] / (gpuN - 8), gpuMs[2] / (gpuN - 8), gpuMs[3] / (gpuN - 8), gpuMs[4] / (gpuN - 8), gpuMs[5] / (gpuN - 8));
        } else if (!strcmp(c, "info")) logf_("state %d pos %d lap %d/%d results %d speed %.1f at %.1f,%.1f armour %.0f peak %.3f gl error %x", gameState, race.playerPos, race.lap, race.totalLaps, race.nResult, car.speed, car.col, car.row, car.armour, snd_peak / 10000.0, glGetError());
        else logf_("unknown test command: %s", c);
        GLenum e = glGetError();
        if (e) logf_("GL error %x after: %s", e, c);
        (void)b;
    }
    ExitProcess(0);
}
