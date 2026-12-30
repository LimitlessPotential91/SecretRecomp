"""Apply the RSRE8P integration to a private copy of a pinned Wii Recomp."""
from pathlib import Path
import hashlib
import json
import re
import shutil
import sys


def put(path, content):
    data = content.encode()
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)


def change(text, before, after):
    if text.count(before) != 1:
        raise RuntimeError(f"Upstream integration point changed: {before!r}")
    return text.replace(before, after)


def archive_callback(text):
    # The asynchronous branch of the archive reader saves its callback in
    # r27, submits a DVD read with a forwarding stub, then publishes r27 to
    # the stub's global slot. Restoring interrupts in the SDK can deliver
    # the reply before that store. The stub only forwards the SDK arguments
    # and clears the slot. Give the SDK the actual callback instead. It
    # saves r7 on this file request before queueing it. The synchronous
    # branch has a separate call site and keeps its original polling path.
    return bind_callback(text, "800b62dc")


def bind_callback(text, return_pc):
    """Keep the local priority, submit and result test. Bypass the late publication."""
    lines = text.splitlines(keepends=True)
    calls = [i for i, line in enumerate(lines) if f"cpu.lr = 0x{return_pc}u;" in line]
    if len(calls) != 1:
        raise RuntimeError("Expected one asynchronous archive request")
    call, = calls
    direct = "cpu.r[7] = cpu.r[27];\n"
    if (call < 2 or call + 1 >= len(lines)
            or not lines[call - 1].startswith("cpu.r[8] = ")
            or not lines[call + 1].startswith("cpu.cr[0] = ")):
        raise RuntimeError("Unexpected archive request arguments or result")
    if lines[call - 2] == direct:
        return text
    # Locate the complete callback argument and its conditional publication
    # in this translation. Never synthesize the original guest instructions.
    start = call - 1
    while start and lines[start - 1].startswith("cpu.r[7] = "):
        start -= 1
    if (start != call - 3 or call + 3 >= len(lines)
            or not lines[call + 2].lstrip().startswith("if (cr_bit(")
            or not lines[call + 3].startswith("wr32(")
            or not lines[call + 3].endswith(", cpu.r[27]);\n")):
        raise RuntimeError("Unexpected archive callback publication")
    return "".join(lines[:start] + [direct] + lines[call - 1:call + 2] + lines[call + 4:])


def local_anchor(body, site):
    """Select a translated operation inside a named local basic block."""
    if isinstance(site, str):
        return site
    marker, operation = site
    if body.count(marker) != 1:
        raise RuntimeError(f"Expected one title marker {marker}")
    start = body.index(marker)
    block = re.split(r"\n(?:L_\w+:|void f_)", body[start:], maxsplit=1)[0]
    match = re.search(r"^" + operation + r"[^;\n]*;", block, re.MULTILINE)
    if not match:
        raise RuntimeError(f"Missing local operation at {marker}")
    return block[:match.end()]


def load_register(marker, register, operation):
    return marker, rf"cpu\.r\[{register}\] = {operation}\("


def local_call(return_pc):
    # The pinned translator writes the return address just before the callee.
    return f"cpu.lr = 0x{return_pc}u;", r"cpu\.lr = 0x" + return_pc + r"u; f_[0-9a-f]+\(\)"


def patch_title(folder):
    # The strap page occupies states 0..2. Keep the original resource setup
    # and continue at the game's next state (the publisher movie).
    boot = folder / "part0042.c"
    body = boot.read_text(encoding="utf8")
    site = local_anchor(body, ("L_8016f298:;", r"cpu\.r\[0\] = \(uint32_t\)\([03]\)(?=;$)"))
    put(boot, change(body, site, re.sub(r"\(0\);$", "(3);", site)))

    # The first player's jump-dash detector reads the forward gesture edge
    # from report byte 51. Preserve the original cooldown and targeting tests.
    patches = {
        "part0002.c": (load_register("L_800665c0:;", 0, "rd8"),
                       " extern int pc_dash(unsigned); if (pc_dash(rd32(cpu.r[31]+364))) cpu.r[0] |= 4u;"),
        "part0016.c": ("void f_800bb7f0(void) { POLL();",
                       " extern void pc_sound_event(unsigned,unsigned); pc_sound_event(cpu.r[3],cpu.lr);"),
        # TObjFlyingBottle tests Jump first and lift separately at report
        # byte 51. Leave jumping out, velocity, gravity and bounds to the game.
        "part0018.c": (load_register("L_800cd74c:;", 0, "rd8s"),
                       " extern unsigned pc_jar_input(unsigned,unsigned);"
                       " cpu.r[0]=pc_jar_input(rd32(cpu.r[31]+220),cpu.r[0]);"),
        "part0044.c": ("void f_8017f5dc(void) { POLL();",
                        " extern void pc_options_row(int); pc_options_row(rd32(cpu.r[30]+80));"),
    }
    legacy = " extern void pc_options_tick(void); pc_options_tick();"
    for name, (anchor, after) in patches.items():
        part = folder / name
        if not part.is_file():
            raise RuntimeError(f"Missing translated title unit {name}")
        body = part.read_text(encoding="utf8").replace(legacy, "")
        anchor = local_anchor(body, anchor)
        body = body.replace(anchor + after, anchor)
        put(part, change(body, anchor, anchor + after))

    # Change the title's access checks, not the serialized mission records.
    # Skill ranks run from -1 through 2. Leave the profile writers and
    # earned-skill calculation alone. Level zero means use the live value.
    query = " extern unsigned pc_overrides(void);"
    level = query + " unsigned level=pc_overrides()>>8;"
    sync = " extern void pc_sync_level(unsigned,GuestFunction,int);"
    legacy_events = {}

    def event(name, pending=False):
        code = f' extern void pc_transition(const char *,int); pc_transition("{name}",{int(pending)});'
        legacy_events[code] = f' extern void pc_result_event(const char *); pc_result_event("{name}");'
        return code

    part = folder / "part0014.c"
    put(part, archive_callback(part.read_text(encoding="utf8")))
    audio = " extern void pc_menu_audio(GuestFunction,int); pc_menu_audio(f_800bb7f0,"
    # Use the title's Display Settings path after profile load and on live
    # changes. Its UI flag setter leaves the selected aspect in r4.
    aspect = (" extern void pc_sync_aspect(int,GuestFunction,GuestFunction,GuestFunction);"
              " pc_sync_aspect({},f_800b816c,f_80180800,f_80084770);")
    # This branch replaces the gesture predicate for the local player only.
    # Keep the original condition for the remaining players.
    part = folder / "part0018.c"
    branch = "if (cr_bit(2)) { goto L_800ceeac; }"
    release = ("extern int pc_catapult(unsigned); if (rd32(cpu.r[30]+468) ? cr_bit(2) :"
               " !pc_catapult(rd32(cpu.r[30]+332))) { goto L_800ceeac; }")
    body = part.read_text(encoding="utf8").replace(release, branch)
    put(part, change(body, branch, release))

    hooks = [
        # The launch ring checks a different gesture edge from an air dash.
        # Only consume a buffered press in the ring's ready state. Never
        # inject it into shared reports used by other objects or players.
        ("part0002.c", load_register("L_80065a78:;", 0, "rd8"),
         " extern int pc_dash(unsigned); if (pc_dash(rd32(cpu.r[31]+364))) cpu.r[0] |= 4u;"),
        # Levitated Ruin's expanding rings latch the player separately.
        # Add Dash to the local shake test only after the ring is ready.
        # Its animation still determines the launch velocity.
        ("part0042.c", ("void f_8017196c(", r"wr8s\(\(cpu\.r\[1\] \+ 204\)"),
         " extern int pc_launch_ring(void); if (!cpu.r[31] && !rd8(cpu.r[30]+108)"
         " && pc_launch_ring()) cpu.r[0]=1;"),
        # Only replace the pitch in the local Night Palace carpet report.
        # The path, limits, horizontal turn and banking stay in the title.
        ("part0050.c", ("L_801a74dc:;", r"wr32s\(\(cpu\.r\[1\] \+ 144\)"),
         " extern float pc_carpet_axis(void); if (!rd32(cpu.r[31]+424))"
         " wr32s(cpu.r[1]+144,double_to_single(pc_carpet_axis()));"),
        # Service UI cues from the active title thread, including when the
        # native cursor hasn't moved. Pause has a separate audio group.
        ("part0043.c", "void f_801777b0(void) { POLL();", audio + "0);"),
        # All main-menu input converges on this accept predicate. Use the
        # same live selection as the transition immediately following it.
        ("part0043.c", local_call("801777b4"),
         " extern int pc_main_blocked(unsigned);"
         " if (cpu.r[3] && pc_main_blocked(rd32(cpu.r[13]-18608))) cpu.r[3]=0;"),
        ("part0023.c", "void f_800f0f10(void) { POLL();", audio + "1);"),
        ("part0044.c", local_call("8017f5e0"), audio + "0);"),
        ("part0048.c", local_call("8019ebd8"), aspect.format("cpu.r[4]")),
        ("part0044.c", audio + "0);", aspect.format("-1")),
        ("part0023.c", audio + "1);", aspect.format("-1")),
        # Status is drawn separately above all Adventure pages. The open
        # branch unhides its root before playing the entry clip. Pair that
        # with the native hide operation only after the exit clip finishes,
        # before restoring the saved parent state (map, mission or Ready).
        ("part0043.c", "L_80179230:;",
         " { Cpu saved=cpu; cpu.r[3]=cpu.r[29]+920; f_8017972c();"
         " cpu.r[4]=1; f_8023dd4c(); cpu=saved; }"),
        # Let the title bind its usual source/destination clips and sound.
        # Restore the action ID before it can be used by the next input.
        ("part0043.c", load_register("L_80177950:;", 0, "rd32"),
         " extern unsigned pc_main_move(unsigned*,unsigned*);"
         " unsigned pc_action=pc_main_move(&cpu.r[30],&cpu.r[0]);"
         " wr32(cpu.r[13]-18608,cpu.r[0]);"),
        ("part0043.c", local_call("80177a4c"),
         " wr32(cpu.r[13]-18608,pc_action);"),
        ("part0023.c", "L_800f144c:;",
         " extern unsigned pc_pause_move(unsigned*,unsigned*);"
         " unsigned pc_previous=rd8(cpu.r[30]+32);"
         " unsigned pc_action=pc_pause_move(&pc_previous,&cpu.r[31]);"),
        ("part0023.c", load_register("L_800f144c:;", 0, "rd8"),
         " cpu.r[0]=pc_previous;"),
        ("part0023.c", load_register("cpu.lr = 0x800f1520u;", 0, "rd8"),
         " cpu.r[0]=pc_previous;"),
        ("part0023.c", local_call("800f15a8"), " cpu.r[31]=pc_action;"),
        # Mounted catapult. Give the original angle integrator its pull
        # target, then test the launch button at the normal release branch.
        ("part0018.c", "cpu.lr = 0x800cee48u;",
         " if (!rd32(cpu.r[30]+468)) cpu.r[4]=0;"),
        ("part0004.c", load_register("void f_80072a74(", 3, "rd32"),
         sync + " pc_sync_level(cpu.r[3],f_80134db0,0);"),
        ("part0035.c", ("L_80134300:;", r"wr32\(\(cpu\.r\[3\] \+ 68\)"),
         sync + " if (!cpu.r[4]) pc_sync_level(cpu.r[3],f_80134db0,1);"),
        ("part0004.c", "void f_80072c44(void) { POLL();",
         query + " if (cpu.lr!=0x8019daccu && cpu.lr!=0x8019e5b8u && (pc_overrides()&2)) { cpu.r[3]=2; return; }"),
        ("part0004.c", "void f_800730b8(void) { POLL();",
         query + " if (cpu.lr!=0x80073068u && (pc_overrides()&2)) { cpu.r[3]=1; return; }"),
        # Skills 001 through 008 have a separate postgame gate. This
        # predicate is shared by the list, equip checks and ring loading.
        ("part0004.c", "void f_80073480(void) { POLL();",
         query + " if (pc_overrides()&2) { cpu.r[3]=0; return; }"),
        # The gauge is an equipped skill. Its two break actions share
        # this predicate, but retain their normal soul cost and cooldowns.
        ("part0004.c", "void f_800729d8(void) { POLL();",
         query + " if (!cpu.r[3] && cpu.r[4]==4 && (pc_overrides()&2)) { cpu.r[3]=1; return; }"),
        ("part0004.c", "void f_80073258(void) { POLL();",
         query + " if (cpu.lr==0x8020b428u && (pc_overrides()&2)) { cpu.r[3]=0xffffffffu; return; }"),
        ("part0035.c", "void f_80134334(void) { POLL();",
         level + " if (level && !cpu.r[4] && cpu.lr!=0x8019e784u) { cpu.r[3]=level; return; }"),
        ("part0044.c", load_register("L_8017a364:;", 0, "rd8"),
         query + " if (!cpu.r[0] && (pc_overrides()&1)) cpu.r[0]=2;"),
        ("part0044.c", load_register("L_8017a45c:;", 6, "rd8"),
         query + " if (!cpu.r[6] && (pc_overrides()&1)) cpu.r[6]=2;"),
        # Mission_get is the fourth notification in the reward sequence.
        # Report an exhausted list only to that popup's iterator.
        ("part0052.c", "void f_801bb544(void) { POLL();",
         query + " if (cpu.lr==0x801b92f0u && (pc_overrides()&1)) { cpu.r[3]=0xffffffffu; return; }"),
        ("part0056.c", ("L_801d6150:;", r"cpu\.r\[0\] = rd32\(\(cpu\.r\[3\] \+ 2576\)"),
         level + " if (level) cpu.r[0]=level;"),
        # Watch only automatic transitions. A player can legitimately
        # leave the pause menu or the results screen open indefinitely.
        ("part0032.c", "L_80122e10:;", event("Mission goal accepted", True)),
        ("part0022.c", "L_800ef130:;", event("Goal archive requested", True)),
        ("part0022.c", "cpu.lr = 0x800ef540u;", event("Goal archive ready", True)),
        ("part0022.c", local_call("800ef8b0"), event("Results music and cue requested", True)),
        ("part0029.c", "L_801163ac:;", event("Results alternate intro ready")),
        ("part0029.c", "L_80116474:;", event("Results intro ready")),
        ("part0023.c", "L_800f0d90:;", event("Pause archive requested", True)),
        ("part0023.c", "L_800f0e10:;", event("Pause archive processed")),
        ("part0023.c", local_call("800f1020"), event("Continue selected", True)),
        ("part0023.c", local_call("800f1a00"), event("Pause dismissed", True)),
        ("part0023.c", local_call("800f1874"), event("Continue animation finished")),
        ("part0023.c", local_call("800f1824"), event("Pause fade finished")),
        ("part0033.c", "void f_80126f60(void) { POLL();",
         " extern void pc_archive_complete(int); pc_archive_complete((int32_t)cpu.r[3]);"),
        ("part0033.c", "void f_80127170(void) { POLL();", event("Waiting for archive cleanup", True)),
        ("part0033.c", "L_801271e4:;", event("Archive cleanup returned")),
        ("part0023.c", "void f_800f01d0(void) { POLL();", event("Results advance requested")),
        # The results screen transfers score, mission and bonus XP to
        # the real profile in increments. A forced level masks those
        # level-ups from readers while SP and thresholds keep advancing.
        # Clear only the results object's XP inputs before it copies them
        # into the animated counters. Leave score and clear flags intact.
        ("part0064.c", "L_8020a04c:;",
         event("Results XP setup") + query + " if (pc_overrides()>>8) { wr32(cpu.r[29]+12,0);"
         " wr32(cpu.r[29]+16,0); wr32(cpu.r[29]+20,0); }"),
    ]
    part = folder / "part0023.c"
    put(part, part.read_text(encoding="utf8").replace(
        " extern int pc_pause_move(void); if (pc_pause_move()) cpu.cr[0]=0;", ""))
    for name, anchor, suffix in hooks:
        part = folder / name
        body = part.read_text(encoding="utf8")
        anchor = local_anchor(body, anchor)
        code = anchor + suffix
        body = body.replace(code, anchor)
        # Replace the whole old hook, including any XP code after it.
        for current, previous in legacy_events.items():
            if suffix.startswith(current):
                body = body.replace(anchor + previous + suffix[len(current):], anchor)
        put(part, change(body, anchor, code))


def windows_gl(text):
    # opengl32.dll only exports GL 1.1. Resolve modern entry points in the
    # render thread, once its context is current. SDL provides the GL types.
    names = sorted(set(re.findall(r"\b(gl[A-Z]\w*)\(", text)))
    declarations = ["#define GLFW_INCLUDE_NONE", "#include <SDL3/SDL_opengl.h>"]
    loads = []
    for name in names:
        declarations.extend([f"static __typeof__(&{name}) pc_{name};", f"#define {name} pc_{name}"])
        loads.append(f'  if (!(pc_{name} = (__typeof__(pc_{name}))glfwGetProcAddress("{name}"))) abort();')
    text = change(text, "#define GLFW_INCLUDE_GLCOREARB", "\n".join(declarations))
    anchor = "glfwMakeContextCurrent(window_handle());"
    return change(text, anchor, anchor + "\n" + "\n".join(loads))


def swap_state(symbols):
    # Store handles belonging to the inactive API without reallocating on each change.
    return "".join(f"""
    static __typeof__({name}) other_{name};
    __typeof__({name}) tmp_{name};
    memcpy(&tmp_{name}, &{name}, sizeof {name});
    memcpy(&{name}, &other_{name}, sizeof {name});
    memcpy(&other_{name}, &tmp_{name}, sizeof {name});
""" for name in symbols.split())


def vulkan_cache(text):
    # Retain upstream shader generation, hashing, GPU objects and workers.
    # Replace the three independently updated files with one atomic snapshot.
    a = text.index("// ---- The cache on disk")
    b = text.index("static double seconds_now", a)
    text = text[:a] + text[b:]
    a = text.index("static void cache_path(")
    b = text.index("static uint32_t stage_find(", a)
    text = text[:a] + text[b:]
    a = text.index("// Each record: the hash")
    b = text.index("void vk_pipelines_start(", a)
    text = text[:a] + '#include "vk_cache.h"\n\n' + text[b:]
    a = text.index("  open_cache();")
    b = text.index("  VkPipelineCacheCreateInfo", a)
    text = text[:a] + """  size_t driver_bytes = 0;
  void *driver_data = open_cache(&driver_bytes);
""" + text[b:]
    text = change(text, "    cache.initialDataSize = 0;", """
    fprintf(stderr, "shader cache: driver rejected the saved data, retrying empty\\n");
    current_snapshot = 0;
    dirty = 1;
    cache.initialDataSize = 0;""")
    text = change(text, "  free(driver_data);", """  free(driver_data);
  if (current_snapshot) {
    pc_progress("current", 1, 1);
    exit(0);
  }""")
    text = change(text, "  shaderc_compile_options_set_target_env(", """
  if (!compiler || !options) {
    fprintf(stderr, "shader: could not initialise shaderc\\n");
    exit(9);
  }
  shaderc_compile_options_set_target_env(""")
    text = change(text, "  if (shaderc_result_get_compilation_status(result)", """
  if (!result) {
    fprintf(stderr, "shader: compiler returned no result\\n");
    exit(9);
  }
  if (shaderc_result_get_compilation_status(result)""")
    a = text.index("  if (stages_file)")
    b = text.index("  shaderc_result_release(result);", a)
    text = text[:a] + "  remember(hash, code, code_bytes);\n" + text[b:]
    a = text.index("    if (pipelines_file)")
    b = text.index("\n  }", a)
    text = text[:a] + "    remember(0, &key, sizeof key);" + text[b:]
    text = change(text, "  __atomic_store_n(&driver_changed, 1, __ATOMIC_RELEASE);", "")
    text = change(text, "    if (write_down && pipelines_file) fwrite(&keys[i], sizeof keys[i], 1, pipelines_file);",
                  "    if (write_down) remember(0, &keys[i], sizeof keys[i]);")
    text = change(text, "  if (write_down && pipelines_file) fflush(pipelines_file);", "")

    # Involve the caller and join only created threads. Single misses do
    # not need to create a thread or initialise another shader compiler.
    text = change(text, "  shaderc_compiler_t own = shaderc_compiler_initialize();",
                  "  shaderc_compiler_t own = unused ? compiler : shaderc_compiler_initialize();\n  if (!own) return NULL;")
    text = change(text, "  shaderc_compiler_release(own);", "  if (!unused) shaderc_compiler_release(own);")
    text = change(text, "static int job_count, next_job;", """
static int job_count, next_job;
static pthread_mutex_t progress_lock = PTHREAD_MUTEX_INITIALIZER;
static int completed;
static void finished_job(const char *phase, int total) {
  if (!pc_warming) return;
  pthread_mutex_lock(&progress_lock);
  pc_progress(phase, ++completed, total);
  pthread_mutex_unlock(&progress_lock);
}""")
    anchor = "    jobs[job].result = compile_text(own, jobs[job].kind, jobs[job].source, jobs[job].bytes);"
    text = change(text, anchor, anchor + '\n    finished_job("stages", job_count);')
    text = change(text, "batch_count;) batch_built[i] = build_pipeline(&batch_keys[i]);", """batch_count;) {
    batch_built[i] = build_pipeline(&batch_keys[i]);
    finished_job("pipelines", batch_count);
  }""")
    for worker, phase, total in (("compile_jobs", "stages", "job_count"), ("build_batch", "pipelines", "wanted")):
        text = change(text, f"""  for (int i = 0; i < workers; i++) pthread_create(&threads[i], 0, {worker}, 0);
  for (int i = 0; i < workers; i++) pthread_join(threads[i], 0);""", f"""  completed = 0;
  if ({total}) pc_progress("{phase}", 0, {total});
  int started = 0;
  while (started + 1 < workers && !pthread_create(&threads[started], 0, {worker}, 0)) started++;
  if (workers) {worker}(&started);
  for (int i = 0; i < started; i++) pthread_join(threads[i], 0);""")
    text = change(text, "shaderc_kind = kind == GX_STAGE_VERTEX ?", "shaderc_kind = kind == 2 ? shaderc_compute_shader : kind == GX_STAGE_VERTEX ?")
    return text + """
void pc_post_start(void) {
  extern void pc_create_post(VkShaderModule, VkPipelineCache);
  static const char source[] =
#include "post.inc"
  ;
  pc_progress("presentation", 0, 1);
  uint64_t hash = text_hash(2, source, sizeof source - 1);
  uint32_t stage = stage_find(hash);
  if (!stage) stage = keep_compiled(hash, compile_text(compiler, 2, source, sizeof source - 1));
  pc_create_post(stages[stage - 1].module, pipeline_cache);
  pc_progress("presentation", 1, 1);
}
"""


def renderer(name, text, source):
    # Only drawing operations are eligible for replay. The GX thread
    # still services CPU requests, resource creation and uploads directly.
    if name in ("gx_draw.c", "gx_shader.c", "gx_copy.c", "gx_efb.c"):
        text = '#include "motion.h"\n' + text
        for method in ("shader_use", "constants_send", "texture_bind", "render_state",
                       "viewport", "scissor", "vertices_send", "draw", "clear", "copy_color", "copy_depth"):
            text = text.replace("gx_backend->" + method + "(", "pc_sink()->" + method + "(")
    if name == "gx_efb.c":
        for hook in ("peek_work(void *argument)", "poke_work(void *argument)", "box_send(int first)", "box_work(void *argument)"):
            anchor = "static void " + hook + " {"
            text = change(text, anchor, anchor + "\n  pc_flush_frame();")
    if name == "gx_copy.c":
        # A write beside a held copy may request an asynchronous read.
        # Queue it against the completed native pass. A direct CPU read
        # still drains the pending commands immediately via read_copy.
        text = change(text, "  else copy->ticket = read_copy(copy);",
                      "  else if (pc_recorder && pictures_shown) copy->read_later=pictures_shown;\n"
                      "  else copy->ticket = read_copy(copy);")
        text += """
void pc_read_exposed(void) {
  EACH_HELD(copy) {
    if (copy->read_later && copy->read_later == pictures_shown && !copy->ticket) {
      copy->read_later = 0;
      copy->ticket = read_copy(copy);
    }
  }
}
"""
        anchor = "static unsigned read_copy(Copy *copy) {"
        text = change(text, anchor, anchor + "\n  pc_flush_frame();")
    if name == "gx_draw.c":
        anchor = "  gx_backend->present(&from);"
        text = change(text, anchor, """
  extern void pc_stage(int,const char *);
  pc_stage(1,"geometry replay");
  pc_finish_frame(&from);
  pc_stage(1,"frame handoff");
""" + anchor + '\n  pc_stage(1,"game or draw commands");')
        text = change(text, "  log_frame_rate();", "  log_frame_rate();\n  pc_start_frame();")
    if name == "gx_vulkan.c":
        # During playback the live XF and TEV registers belong to the
        # end of the frame. Skip shortcuts that would consult them.
        text = "extern int pc_replaying;\n" + text
        for hook in ("draw_covers_pass(int primitive, int count, const VkRect2D *area)",
                     "redraws_newest_copy(int count)", "cover_band(int count, float box[4])"):
            anchor = "static int " + hook + " {"
            text = change(text, anchor, anchor + "\n  if (pc_replaying) return 0;")
        text = change(text, "gx_bounds_known = viewport_wanted", "gx_bounds_known = !pc_replaying && viewport_wanted")
        text = change(text, "usable = !off && !empty_layer.off", "usable = !pc_replaying && !off && !empty_layer.off")
    if name == "gx_tev.c":
        # Keep the indirect LOD selector in the shader key. Water samples a
        # reflection and a second mipmapped texture through rippled UVs.
        text = change(text, "  s->indirect = s->indirect_used = 1;", """
  s->indirect = 1;
  s->indirect_used = 1 + ((command >> 19) & 1);""")
        text = change(text,
            '    gx_text_add(text, "    vec4 T = textureLod(map%d, stepped / map_size[%d].xy, 0.0).", s->map, s->map);',
            '''    gx_text_add(text, "    vec2 coord = stepped / map_size[%d].xy;\\n", s->map);
    if (s->indirect_used == 2) {
      gx_text_add(text, "    vec2 lodCoord = scaled / map_size[%d].xy;\\n", s->map);
      if (key->biased_maps & (1u << s->map))
        gx_text_add(text, "    lodCoord *= exp2(map_bias[%d].%c);\\n", s->map / BIASES_PER_VALUE, "xyzw"[s->map % BIASES_PER_VALUE]);
      gx_text_add(text, "    vec4 T = textureGrad(map%d, coord, dFdx(lodCoord), dFdy(lodCoord)).", s->map);
    } else {
      gx_text_add(text, "    vec4 T = texture(map%d, coord", s->map);
      if (key->biased_maps & (1u << s->map))
        gx_text_add(text, ", map_bias[%d].%c", s->map / BIASES_PER_VALUE, "xyzw"[s->map % BIASES_PER_VALUE]);
      gx_text_add(text, ").");
    }''')
    if name == "gx_shader.c":
        text = '#include "pc_profile.h"\n' + text
        anchor = "void gx_shader_prepare(const GxRecipe *recipes, unsigned count) {"
        text = change(text, anchor, """
void pc_prepare_programs(const GxRecipe *recipes, unsigned count, GxShader *output) {
  uint64_t t = output ? pc_profile_start() : 0;""")
        text = change(text, "  if (gx_backend->pipelines_prepare) gx_backend->pipelines_prepare", """
  pc_profile_end(PC_SHADER, t);
  if (output) memcpy(output, programs_made, count * sizeof *output);
  t = output ? pc_profile_start() : 0;
  if (gx_backend->pipelines_prepare) gx_backend->pipelines_prepare""")
        text = change(text, "  free(programs_made);", "  pc_profile_end(PC_PIPELINE, t);\n  free(programs_made);")
        text += "\n" + anchor + "\n  pc_prepare_programs(recipes, count, NULL);\n}\n"
        anchor = "  unsigned built_before = built_count;"
        text = change(text, "  unsigned program = program_for(&key);",
                      "  unsigned program = cached ? cached : program_for(&key);")
        text = change(text, anchor, """
  unsigned cached = find(&programs, &key);
  if (!bounding_box && !cached && pc_defer_shader(tev, vertex)) {
    in_use = key;
    anything_used = 1;
    return;
  }
""" + anchor)
        text = change(text, "  static int anything_used;", "")
        text = change(text, "void gx_shader_use(", "static int anything_used;\nvoid gx_shader_use(")
        text += "void pc_shader_reset(void) { anything_used=0; }\nvoid pc_swap_shaders(void) {" + swap_state(
            "fragment_shaders vertex_shaders programs built built_count built_capacity") + """
    fragment_shaders.key_bytes=sizeof(FragmentKey);
    vertex_shaders.key_bytes=sizeof(VertexKey);
    programs.key_bytes=sizeof(ProgramKey);
    anything_used=0;
}
"""
    if name == "gx_copy.c":
        text += """
void pc_swap_copies(void) {
    EACH_HELD(item) { write_back(item,"switching renderer"); }
""" + swap_state("copies older copy_count spare freed spare_count freed_count") + """
    for (int i=0;i<copy_count;i++) copies[i].live=0;
    index_places();
}
"""
    if name == "gx_draw.c":
        text = change(text, "static CacheEntry cache[CACHE_SLOTS];", """
static CacheEntry pc_caches[2][CACHE_SLOTS], *cache;
static int initialized[2];""")
        text = change(text, "  started = 1;", """
  int gl=gx_backend==&gx_backend_opengl;
  initialized[gl]=1;
  cache=pc_caches[gl];
  if (started) return;
  started = 1;""")
        text = change(text, "void gx_present(void)", '#include "gx_switch.h"\nvoid gx_present(void)')
        text = change(text, "  gx_copy_frame_shown();", "  gx_copy_frame_shown();\n  pc_reconfigure();")
    if name in ("gx_vulkan_device.c", "gx_vulkan.c", "gx_vulkan_pipeline.c", "gx_recipes.c"):
        text = '#include "pc_profile.h"\n' + text
        for line in text.splitlines():
            if "vk_check(vkWaitForFences(" in line or "result = vkAllocateMemory(" in line:
                phase = "PC_FENCE" if "vkWait" in line else "PC_ALLOCATION"
                text = change(text, line, "  { uint64_t t = pc_profile_start();\n" + line +
                              f"\n    pc_profile_end({phase}, t); }}")
    if name == "gx_vulkan_pipeline.c":
        anchor = "  return keep_compiled(hash, compile_text(compiler, kind, source, bytes));"
        text = change(text, anchor, """
  uint64_t t = pc_profile_start();
  shaderc_compilation_result_t result = compile_text(compiler, kind, source, bytes);
  pc_profile_end(PC_SHADER, t);
  return keep_compiled(hash, result);""")
        anchor = "    slot->pipeline = build_pipeline(&key);"
        text = change(text, anchor, "    uint64_t t = pc_profile_start();\n" + anchor +
                      "\n    pc_profile_end(PC_PIPELINE, t);")
        anchor = "  build_many(keys, count, 1);"
        text = change(text, anchor, "  gx_stats.new_pipelines += build_many(keys, count, 1);")
        text = vulkan_cache(text)
    if name == "gx_recipes.c":
        text = '#include <errno.h>\n#include "pc_cache.h"\n' + text
        text = change(text, '  if (getenv("WII_RECOMP_NO_SHADER_CACHE") || !title) return;', """
  const char *off = getenv("WII_RECOMP_NO_SHADER_CACHE");
  if ((off && *off && strcmp(off,"0")) || !title) return;""")
        anchor = "static int keep_all("
        text = change(text, anchor, '#include "recipes.h"\n' + anchor)
        text = change(text, "    if (keep(&recipe)", """
    if (!valid_recipe(&recipe)) {
      fprintf(stderr, "shader recipes: invalid rendering state, skipping record\\n");
      if (pc_warming) exit(10);
      added = -1;
      continue;
    }
    if (keep(&recipe)""")
        text = change(text, "size > 0 ? malloc((size_t)size) : 0;", "size > 0 && size <= 16384 * (long)sizeof(GxRecipe) + (long)sizeof(RecipeHeader) ? malloc((size_t)size) : 0;")
        text = change(text, "  file = own >= 0", """
  if (pc_warming && own < 0 && pc_recipe_id() != 1) {
    fprintf(stderr, "shader recipes: incomplete or incompatible file\\n");
    exit(10);
  }
  if (!pc_warming) file = own >= 0""")
        text = change(text, "  if (!recipe_count) return;", '  pc_progress("recipes", 0, recipe_count);\n  if (!recipe_count) return;')
        text = change(text, "  gx_shader_prepare(recipes, recipe_count);", """
  // Bound temporary shader source memory for long-lived profiles.
  for (unsigned at = 0; at < recipe_count;) {
    unsigned n = recipe_count - at;
    if (n > 256) n = 256;
    gx_shader_prepare(recipes + at, n);
    at += n;
    pc_progress("recipes", at, recipe_count);
  }""")
        anchor = "  fwrite(&recipe, sizeof recipe, 1, file);"
        text = change(text, anchor, "  uint64_t io = pc_profile_start();\n" + anchor)
        text = change(text, "  fflush(file);", "  fflush(file); pc_profile_end(PC_CACHE_IO, io);")
    if name == "gx_vulkan_device.c":
        # The CPU fills the texture upload ring, then a transfer copies
        # it to the final device-local image. Prefer cached host memory
        # for this ring only. The existing coherent fallback still applies.
        usage = "STAGING_RING_BYTES, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT"
        text = change(text, f"vk_create_ring({usage})",
                      f"create_ring({usage}, VK_MEMORY_PROPERTY_HOST_CACHED_BIT)")
        text = change(text, '#include "gx_vulkan.h"', '#include "gx_vulkan.h"\n#include "vk_portability.h"')
        start = text.index("  VkPhysicalDevicePortabilitySubsetFeaturesKHR portability")
        end = text.index("  vk_check(vkCreateDevice(", start)
        text = text[:start] + """  PcPortabilityFeatures portability;
  if (device_has_extension(vk.physical, PORTABILITY_SUBSET))
    pc_enable_portability(vk.physical, &info, extensions, &portability);
""" + text[end:]
        text = change(text, "    if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presents)",
                      "    if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && presents)")
        text = change(text, "  const char **needed = window ? glfwGetRequiredInstanceExtensions(&window_extensions) : 0;", """
  extern const char *const *pc_extensions(uint32_t *);
  const char *const *needed = window ? glfwGetRequiredInstanceExtensions(&window_extensions) : pc_extensions(&window_extensions);""")
        anchor = '  vk_check(vkQueueSubmit(vk.queue, 1, &info, frame->fence), "submitting commands");'
        text = change(text, anchor, """
  extern void pc_submit_lock(void),pc_unlock(void),pc_stage(int,const char *);
  pc_stage(1,"Vulkan queue wait");
  pc_submit_lock();
  pc_stage(1,"Vulkan submit");
""" + anchor + """
  extern void pc_publish(void);
  pc_publish();
  pc_unlock();
  pc_stage(1,"Vulkan submission complete");""")
    if name == "gx_vulkan.c":
        text = "extern void pc_queue_idle(void);\n" + text.replace("vkQueueWaitIdle(vk.queue)", "pc_queue_idle()")
        # The upstream heuristic splits long render passes to overlap GPU
        # work with emulation. On the queue shared with SDL each such split
        # can block behind another VSync. Keep the replay and native view
        # together. Required drains, reads and explicit overrides still work.
        text = change(text, '  if (kick_draws < 0) kick_draws = getenv("WII_RECOMP_KICK_DRAWS") ? atoi(getenv("WII_RECOMP_KICK_DRAWS")) : KICK_DRAWS;', """
  extern int pc_shared;
  if (kick_draws < 0) {
    const char *override = getenv("WII_RECOMP_KICK_DRAWS");
    kick_draws = override ? atoi(override) : (pc_shared ? 0 : KICK_DRAWS);
  }""")
        anchor = "  if (vk_picture_sink) read_picture_back(frame->draw, from);"
        text = change(text, anchor, """
  extern int pc_shared;
  extern void pc_copy_gpu(VkCommandBuffer,VkImage,VkRect2D);
  if (pc_shared) {
    efb_color_to_source(frame->draw);
    pc_copy_gpu(frame->draw,vk.efb_color,clip_to_efb(from));
    efb_color_to_target(frame->draw);
  }
""" + anchor)
        for call in ("read_picture_back(frame->draw, from)", "hand_picture_over(frame)"):
            anchor = "if (vk_picture_sink) " + call + ";"
            text = change(text, anchor, "if (vk_picture_sink && (!pc_sample || vk_picture_sink==pc_frame)) " + call + ";")
        text = "extern int pc_sample;\nextern void pc_frame(const unsigned char *,int,int);\n" + text
        text = change(text, "  VkDeviceMemory color_memory, depth_memory;", "  vk_scale=gx_scale_numerator;")
        text = change(text, "  VkDeviceMemory scratch_memory;", "")
        text = change(text, "static void create_efb(", """
static int vk_scale;
static VkDeviceMemory color_memory,depth_memory,scratch_memory;
static void create_efb(""")
        text = change(text, "  vk_create_device();", "  if (!vk.device) vk_create_device();")
        text = change(text, "vk_create_instance_and_surface(window);", "if (!vk.instance) vk_create_instance_and_surface(window);")
        text = change(text, "picture_ring = vk_create_ring((VkDeviceSize)EFB_PIXEL_WIDTH * EFB_PIXEL_HEIGHT * BYTES_PER_PIXEL, VK_BUFFER_USAGE_TRANSFER_DST_BIT)",
                      "picture_ring = vk_create_read_ring((VkDeviceSize)EFB_PIXEL_WIDTH * EFB_PIXEL_HEIGHT * BYTES_PER_PIXEL)")
        # Clear pipelines have no game recipe. Warm their finite set of
        # write masks even on a first install, using the normal GX stages.
        text = '#include "pc_cache.h"\n' + text
        anchor = "  clear_shader = vk_shader_link(vk_stage_compile(GX_STAGE_VERTEX, clear_vertex_source), vk_stage_compile(GX_STAGE_FRAGMENT, clear_fragment_source));"
        text = change(text, anchor, "")
        text = change(text, "  vk_create_frames();", anchor + """
  extern void pc_post_start(void);
  extern int pc_shared;
  if (pc_shared || pc_warming) pc_post_start();
  if (pc_warming) {
    for (unsigned mask = 1; mask < 8; mask++) {
      GxRenderState state = {.color_write = mask & 1, .alpha_write = (mask >> 1) & 1,
                             .depth_test_on = mask >> 2, .depth_write = mask >> 2, .depth_test = GX_TEST_ALWAYS};
      vk_pipeline_prepare(clear_shader, &state);
      pc_progress("clears", mask, 7);
    }
    return;
  }
  vk_create_frames();""")
        text += '\nextern void pc_device_idle(void);\n#include "vk_target.h"\n'
    if name == "gx_gl.c":
        start = text.index("  GLuint color, depth;")
        end = text.index("  glGenFramebuffers(1, &copy_framebuffer);", start)
        text = text[:start] + "  pc_gl_resize();\n" + text[end:]
        text = text.replace("glBindFramebuffer(GL_READ_FRAMEBUFFER, efb);", "pc_readable(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);")
        text = change(text, "static void start(", (source / "gl_target.h").read_text() + "\nstatic void start(")
        text = change(text, "static void vertices_send(", "static void send_immediate(")
        text = change(text, "static void draw(", "static void draw_immediate(")
        text = change(text, "static void clear(", (source / "gl_batch.h").read_text() + "\nstatic void clear(")
        text = change(text, "static GLuint compile(", "static void flush_strips(void);\nstatic GLuint compile(")
        # Only an actual state change needs to drain pending strips.
        for anchor in ["glUseProgram(program);", "glUseProgram(shader);", "memcpy(block->last, data, bytes);"]:
            text = change(text, anchor, "flush_strips(); " + anchor)
        for fn in ("render_state", "viewport", "set_scissor", "texture_upload", "texture_bind",
                   "clear", "prepare_copy", "present", "read_texture", "read_picture", "poke"):
            heading = re.search(r"static (?:void|unsigned) " + fn + r"\([^)]*\) \{", text)[0]
            text = change(text, heading, heading + "\n  flush_strips();")
        start = text.index("static void shot(")
        end = text.index("static void present(", start)
        text = text[:start] + (source / "gl_read.h").read_text() + (source / "gl_post.h").read_text() + text[end:]
        text = change(text, "  shot(from);", "  pc_gl_filter();\n  shot(from);")
        text = "extern int pc_sample;\n" + text
        if sys.platform == "win32":
            text = windows_gl(text)
    return text


def runtime(upstream, work, source):
    target = work / "runtime"
    target.mkdir(parents=True, exist_ok=True)
    for file in (upstream / "runtime").rglob("*"):
        if not file.is_file() or file.name == "window.c":
            continue
        dest = target / file.relative_to(upstream / "runtime")
        dest.parent.mkdir(parents=True, exist_ok=True)
        if file.name == "gx_vulkan.h" and sys.platform == "win32":
            # Already defined before forced includes by the Windows compile rule.
            header = file.read_text(encoding="utf8")
            header = header.replace("#define VK_ENABLE_BETA_EXTENSIONS", "#ifndef VK_ENABLE_BETA_EXTENSIONS\n#define VK_ENABLE_BETA_EXTENSIONS").replace("#include <vulkan/vulkan.h>", "#endif\n#include <vulkan/vulkan.h>")
            if not dest.exists() or dest.read_text(encoding="utf8") != header:
                dest.write_text(header, encoding="utf8")
            continue
        if file.suffix != ".c":
            if not dest.exists() or dest.read_bytes() != file.read_bytes():
                shutil.copyfile(file, dest)
            continue
        text = file.read_text(encoding="utf8")
        if file.name == "main.c":
            if sys.platform == "win32":
                # Clang's cpuid.h macro conflicts with SDL's MinGW intrin.h.
                text = change(text, "#include <cpuid.h>", "#include <intrin.h>\n#include <cpuid.h>")
            anchor = "int main(int count, char **arguments) {"
            text = change(text, anchor, '#include "pc.h"\n' + anchor + '\n  pc_init(&count, &arguments);')
            text = change(text, "  gx_choose_scale();", """  gx_choose_scale();
  pc_scale();
  if (pc_warming) return pc_warmup();""")
            text = '#include "pc_cache.h"\n' + text
        elif file.name == "debug.c":
            # Use the existing guest-thread reporters. The observer must
            # never walk stacks or inspect the live IPC queue itself.
            text = change(text, "  if (debug_threads_now) {", """  extern int pc_take_snapshot(void);
  if (pc_take_snapshot()) {
    interrupts_describe();
    hardware_describe();
    debug_threads();
    report_next_sound = 1;
  }
  if (debug_threads_now) {""")
            anchor = "static void report_sound(uint64_t second) {"
            text = change(text, anchor, "static int report_next_sound;\n" + anchor)
            anchor = "  if (!lost && (!every || counts.fill_low == UINT32_MAX)) return;"
            text = change(text, anchor, """  if (!report_next_sound && !lost && (!every || counts.fill_low == UINT32_MAX)) return;
  report_next_sound = 0;""")
            text = change(text, "  if (gap_ms > 20) {", """
  extern void pc_timing(float,double,double,double,double,double,double,double);
  pc_timing(gap_ms,stage_ticks[STAGE_IDLE]/60750.,stage_ticks[STAGE_STREAM]/60750.,
            stage_ticks[STAGE_PRESENT]/60750.,stage_ticks[STAGE_HANDED]/60750.,
            stage_ticks[STAGE_DISC]/60750.,stage_ticks[STAGE_AUDIO]/60750.,longest_idle/60750.);
  if (gap_ms > 42 && frame_log) {""")
        elif file.name == "drive.c":
            anchor = '    open_file = fopen(sources[source], "rb");'
            text = change(text, anchor, '    extern void pc_note(const char *,int); pc_note(sources[source],1);\n' + anchor)
        elif file.name == "console.c":
            anchor = "  files_save_all();\n  profile_save();\n  gap_flush();\n  dsp_record_end();"
            text = change(text, anchor, anchor + '\n  extern void pc_end_test(void); pc_end_test();')
        elif file.name == "files.c":
            anchor = '  saves = chosen && *chosen ? chosen : "recomp/build/saves";'
            text = change(text, anchor, anchor + '\n  extern void pc_save_root(const char *); pc_save_root(saves);')
            text = change(text, 'snprintf(out, size, "%s%s", saves, path);',
                          'extern void pc_save_path(const char *,char *,unsigned long); pc_save_path(path,out,size);')
        elif file.name == "input.c":
            # Sample on the guest controller clock, even between presented frames.
            anchor = "  // A shake swings the remote back and forth along its length."
            text = change(text, anchor, """
  extern int pc_shaking(void);
  if (!player && pc_shaking()) {
    float swing = (now / (SHAKE_SWING_MS * TICKS_PER_MS)) % 2 ? 3.f : -3.f;
    out->accel[1] += swing;
    out->accel[2] -= swing;
  }
""" + anchor)
        elif file.name == "pads.c":
            # SDL virtual trigger axes return to the negative endpoint at rest.
            text = change(text, "SDL_JOYSTICK_AXIS_MAX : 0);", "SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);")
            text = change(text, "  SDL_Event event;", '  SDL_Event event;\n  extern void pc_event(const SDL_Event *);')
            text = change(text, "while (SDL_PollEvent(&event)) {",
                          "while (SDL_PollEvent(&event)) {\n    pc_event(&event);")
            text = change(text, "  input_pad_buttons(player, pad_wii_buttons(&state, layout));", """
  if (player == 0) {
    extern void pc_pad(SDL_Gamepad *, const float *, const float *, float, float);
    pc_pad(pad->gamepad, pad->accel, pad->gyro, pad->pointer.x, pad->pointer.y);
    input_pad_sampled(0);
    show_outputs(pad, now_ms);
    return;
  }
  input_pad_buttons(player, pad_wii_buttons(&state, layout));""")
        elif file.name == "gx_gl.c":
            start = text.index("  int window_width, window_height;", text.index("static void present("))
            end = text.index("  glBindFramebuffer(GL_FRAMEBUFFER, efb);", start)
            text = text[:start] + "  glBindFramebuffer(GL_READ_FRAMEBUFFER, efb);\n  shot(from);\n" + text[end:]
        elif file.name == "gx_texture.c":
            anchor = "  if (memo && memo->key == identity) return texture;"
            text = change(text, anchor, """
  extern unsigned pc_atlas(uint64_t, int, int);
  unsigned marks = memo ? pc_atlas(memo->bytes_hash, width, height) : 0;
  identity ^= marks;
""" + anchor)
            text = change(text, "  texture.rgba = pixels;", """
  extern void pc_marks(uint8_t *, unsigned);
  if (marks) pc_marks(pixels, marks);
  extern void pc_lettering(uint64_t,unsigned,unsigned,uint8_t *);
  if (memo) pc_lettering(memo->bytes_hash,width,height,pixels);
  texture.rgba = pixels;""")
        elif file.name == "gx_transform.c":
            anchor = "  read_projection(values.projection);"
            text = change(text, anchor, anchor + """
  extern int pc_wanted_aa(void);
  if (!gx.xf[XF_PROJECTION+PROJECTION_ORTHOGRAPHIC] && pc_wanted_aa()==3) {
    float offset=(gx_frame_number()&1 ? .5f : -.5f)*gx_scale_denominator/gx_scale_numerator;
    values.projection[0][2] += offset/EFB_WIDTH;
    values.projection[1][2] -= offset/EFB_HEIGHT;
  }""")
        elif file.name == "gx_draw.c":
            # GX shifts both the viewport and clip rectangle for the centred
            # bloom, shadow and reflection targets. Moving only the scissor
            # clips the textured quad and leaves stale pixels in the EFB.
            text = change(text, "  viewport_depth(&viewport.depth_near, &viewport.depth_far);", """
  unsigned origin = gx.bp[BP_SCISSOR_OFFSET];
  viewport.x += VIEWPORT_ORIGIN - 2 * (int)(origin & 0x3ff);
  viewport.y += VIEWPORT_ORIGIN - 2 * (int)((origin >> 10) & 0x3ff);
  viewport_depth(&viewport.depth_near, &viewport.depth_far);""")
            text = change(text, "static void bind_texture(int map) {", """static uint64_t first_hash; static unsigned pc_draws, pc_vertices, pc_uploads;
static void bind_texture(int map) {
  if (!map) first_hash=0;""")
            text = change(text, "  }\n}\n\n// No graphics API", """  }
  if (!map) first_hash=entry->memo.bytes_hash;
}

// No graphics API""")
            anchor = "  if (gx_inspect_draw("
            text = change(text, anchor, """
  pc_draws++; pc_vertices+=count;
  extern int pc_scene_draw(uint64_t, Vertex *, int, int);
  if (pc_scene_draw(last.maps & 1 ? first_hash : 0, gx_reserved, count, primitive)) {
    last.valid = 0;
    return;
  }
""" + anchor)
            text = change(text, "  gx_inspect_frame();", """
  extern void pc_scene_frame(void);
  extern void pc_graphics(unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned);
  pc_graphics(pc_draws,pc_vertices,pc_uploads,gx_stats.copies,gx_stats.new_shaders,gx_stats.new_pipelines,gx_stats.waited_reads);
  pc_draws=pc_vertices=pc_uploads=0;
  pc_scene_frame();
  gx_inspect_frame();""")
            # A cache slot is checked once per frame. Only eviction of a
            # slot used this frame may replace pixels of a pending draw.
            anchor = "  cache[first].address = address;"
            text = change(text, anchor, "  if (cache[first].checked_frame == frames + 1) pc_flush_frame();\n" + anchor)
            text = '#include "pc_profile.h"\n' + text
            anchor = "    DecodedTexture texture = gx_decode_texture(map, &entry->memo);"
            text = change(text, anchor, "    uint64_t t = pc_profile_start();\n" + anchor +
                          "\n    pc_profile_end(PC_DECODE, t);")
            anchor = "gx_backend->texture_upload(entry->texture, texture.width, texture.height, texture.levels, texture.rgba);"
            text = change(text, "    if (texture.rgba) " + anchor, """
    if (texture.rgba) {
      pc_uploads++;
      t = pc_profile_start();
      """ + anchor + """
      pc_profile_end(PC_UPLOAD, t);
    }""")
        elif file.name == "gx_shot.c":
            text = change(text, "  vk_picture_sink = 0;", """
  extern void pc_frame(const uint8_t *, int, int);
  extern int pc_shared;
  vk_picture_sink = pc_shared ? 0 : pc_frame;""")
        put(dest, renderer(file.name, text, source))
    shader = (source / "post.comp").read_text(encoding="utf8")
    common = shader[shader.index("const vec3 weights"):shader.index("vec3 filterAt")]
    common += shader[shader.index("vec3 filterAt"):shader.index("void main()")]
    put(target / "filter.inc", "\n".join(json.dumps(line) for line in common.splitlines(True)))
    put(target / "post.inc", "\n".join(json.dumps(line) for line in shader.splitlines(True)))
    for file in source.iterdir():
        if file.suffix in {".c", ".h"}:
            put(target / file.name, file.read_text(encoding="utf8"))
    # Fingerprint the integrated renderer, including generated shader text.
    digest = hashlib.sha256()
    for file in sorted(target.iterdir()):
        if file.name.startswith(("gx_", "vk_")) or file.name in ("gpu.c", "post.inc", "pc_cache.h", "recipes.h"):
            if file.is_file():
                digest.update(file.name.encode() + b"\0" + file.read_bytes())
    put(target / "cache_build.h", f"#define PC_RENDERER_ID 0x{digest.hexdigest()[:16]}ull\n")
    (work / "translate").mkdir(exist_ok=True)
    shutil.copyfile(upstream / "translate/title.def", work / "translate/title.def")
