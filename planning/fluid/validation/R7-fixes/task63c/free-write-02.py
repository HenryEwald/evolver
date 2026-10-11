import collections
import time
import gdb


live = {}
allocator_depth = collections.defaultdict(int)
candidates = []
diagnostics = []
crt_heap = 0
teardown = False
trace_active = True
entry_count = 0
selected_count = 0
size_queries = 0
diagnostic_call = False
started = time.monotonic()


def thread_id():
    return gdb.selected_thread().ptid


def stack_lines(limit=20):
    result = []
    frame = gdb.newest_frame()
    while frame and len(result) < limit:
        pc = frame.pc()
        name = frame.name() or "unknown"
        module = gdb.solib_name(pc) or "main-executable"
        result.append("0x{:x} {} {}".format(pc, name, module))
        frame = frame.older()
    return result


def register(name):
    return int(gdb.parse_and_eval("$" + name))


def remove_candidate(candidate, reason):
    print("DISARM candidate={} reason={} elapsed={:.3f}".format(candidate["id"], reason, time.monotonic() - started))
    for watch in candidate["watches"]:
        if watch.is_valid():
            watch.delete()
    if candidate in candidates:
        candidates.remove(candidate)


def disable_trace(reason):
    global trace_active
    if not trace_active:
        return
    trace_active = False
    print("TRACE_END reason={} entries={} selected={} sizeQueries={} elapsed={:.3f}".format(reason, entry_count, selected_count, size_queries, time.monotonic() - started))
    for breakpoint in diagnostics:
        if breakpoint.is_valid():
            breakpoint.enabled = False
    for candidate in list(candidates):
        remove_candidate(candidate, "trace-end")


def within_bound():
    if not trace_active:
        return False
    if entry_count >= 50000:
        disable_trace("50000-entry-bound")
    elif selected_count >= 32:
        disable_trace("32-candidate-bound")
    elif size_queries >= 128:
        disable_trace("128-preexisting-size-query-bound")
    elif time.monotonic() - started >= 120:
        disable_trace("120-second-trace-bound")
    return trace_active


def exclude_reuse(pointer, size):
    for candidate in list(candidates):
        if any(pointer <= watch.address < pointer + size for watch in candidate["watches"]):
            print("LIVE_REUSE candidate={} new=0x{:x} size={}".format(candidate["id"], pointer, size))
            remove_candidate(candidate, "successful-allocation-reuse")


class FreedWatch(gdb.Breakpoint):
    def __init__(self, candidate, offset):
        self.candidate = candidate
        self.address = candidate["pointer"] + offset
        self.offset = offset
        self.last_value = None
        expression = "*(unsigned long long*)0x{:x}".format(self.address)
        super().__init__(expression, type=gdb.BP_WATCHPOINT, wp_class=gdb.WP_WRITE)
        self.last_value = int(gdb.parse_and_eval(expression))
        print("ARM candidate={} watch={} address=0x{:x} userOffset=0x{:x} initial=0x{:x}".format(candidate["id"], self.number, self.address, offset, self.last_value))

    def stop(self):
        if not within_bound():
            return False
        current_value = int(gdb.parse_and_eval("*(unsigned long long*)0x{:x}".format(self.address)))
        previous_value = self.last_value
        self.last_value = current_value
        if allocator_depth[thread_id()] > 0:
            print("ALLOCATOR_WRITE candidate={} address=0x{:x} old={} new=0x{:x} depth={}".format(self.candidate["id"], self.address, previous_value, current_value, allocator_depth[thread_id()]))
            return False
        overlap = [(pointer, record["size"]) for pointer, record in live.items() if pointer <= self.address < pointer + record["size"]]
        if overlap:
            print("LIVE_OVERLAP_LIMITATION candidate={} ranges={}".format(self.candidate["id"], overlap))
            remove_candidate(self.candidate, "live-overlap")
            return False
        print("FREED_WRITE_WITNESS candidate={} address=0x{:x} pc=0x{:x} old={} new=0x{:x}".format(self.candidate["id"], self.address, register("pc"), previous_value, current_value))
        print("WITNESS_PROVENANCE {}".format(self.candidate))
        gdb.execute("x/12i $pc-20")
        gdb.execute("thread apply all bt 20")
        gdb.execute("info registers")
        disable_trace("first-freed-write-witness")
        return True


def arm_candidate(pointer, record, free_stack):
    global selected_count
    if not within_bound():
        return
    if not any("Qt6Widgets.dll" in line or "Qt6Gui.dll" in line for line in free_stack):
        print("CANDIDATE_SKIP pointer=0x{:x} size={} reason=no-qt-provenance".format(pointer, record["size"]))
        return
    if not any("QWidgetPrivate" in line or "QCheckBox" in line for line in free_stack):
        print("CANDIDATE_SKIP pointer=0x{:x} size={} reason=no-preferred-widget-destruction".format(pointer, record["size"]))
        return
    if len(candidates) == 2:
        remove_candidate(candidates[0], "FIFO-two-candidate-coverage-limit")
    selected_count += 1
    candidate = {"id": selected_count, "pointer": pointer, "size": record["size"], "allocationStack": record["stack"], "freeStack": free_stack, "freedSuccessfully": True, "watches": []}
    print("CANDIDATE {}".format(candidate))
    try:
        raw = bytes(gdb.selected_inferior().read_memory(pointer - 16, 176))
        print("FREE_RAW candidate={} start=0x{:x} bytes={}".format(selected_count, pointer - 16, raw.hex()))
        candidates.append(candidate)
        for offset in (0x70, 0x80):
            candidate["watches"].append(FreedWatch(candidate, offset))
    except gdb.error as error:
        print("WATCH_UNSUPPORTED candidate={} {}".format(selected_count, error))
        disable_trace("unsupported-hardware-watch-or-memory")


class AllocatorReturn(gdb.FinishBreakpoint):
    def __init__(self, kind, owner, pointer, size, origin):
        super().__init__(gdb.newest_frame(), internal=True)
        self.kind = kind
        self.owner = owner
        self.pointer = pointer
        self.size = size
        self.origin = origin
        diagnostics.append(self)

    def stop(self):
        allocator_depth[self.owner] -= 1
        if not within_bound():
            return False
        returned = register("rax")
        if self.kind == "free":
            record = live.pop(self.pointer, None) if returned else None
            if teardown and returned and record and record["size"] in (320, 336):
                print("FREE_SUCCESS pointer=0x{:x} size={} thread={}".format(self.pointer, record["size"], self.owner))
                arm_candidate(self.pointer, record, self.origin)
            elif teardown and returned and record is None:
                print("UNTRACKED_FREE pointer=0x{:x} thread={}".format(self.pointer, self.owner))
        elif returned:
            if self.kind == "reallocate":
                live.pop(self.pointer, None)
            exclude_reuse(returned, self.size)
            live[returned] = {"size": self.size, "stack": self.origin}
            if self.size in (320, 336):
                print("ALLOC_MATCH kind={} pointer=0x{:x} size={} stack={}".format(self.kind, returned, self.size, self.origin))
        return False


class AllocatorEntry(gdb.Breakpoint):
    def __init__(self, address, kind):
        super().__init__("*0x{:x}".format(address))
        self.kind = kind
        diagnostics.append(self)

    def stop(self):
        global entry_count
        global size_queries
        global diagnostic_call
        if diagnostic_call:
            print("AMBIGUOUS_DIAGNOSTIC_REENTRANCY kind={}".format(self.kind))
            disable_trace("diagnostic-call-allocator-reentrancy")
            return False
        if register("rcx") != crt_heap:
            return False
        entry_count += 1
        if not within_bound():
            return False
        owner = thread_id()
        pointer = register("r8") if self.kind in ("free", "reallocate") else 0
        size = register("r9") if self.kind == "reallocate" else register("r8") if self.kind == "allocate" else 0
        record = live.get(pointer)
        want_stack = size in (320, 336) or self.kind == "free" and (record and record["size"] in (320, 336) or teardown and record is None)
        origin = stack_lines() if want_stack else []
        if self.kind == "free" and pointer and record is None and teardown:
            qt_origin = any("Qt6Widgets.dll" in line or "Qt6Gui.dll" in line for line in origin)
            widget_origin = any("QWidgetPrivate" in line or "QCheckBox" in line for line in origin)
            if qt_origin and widget_origin:
                size_queries += 1
                expression = "((unsigned long long (*)(void*, unsigned long, void*)) HeapSize)((void*){}, 0, (void*){})".format(crt_heap, pointer)
                diagnostic_call = True
                try:
                    measured_size = int(gdb.parse_and_eval(expression))
                    print("PREEXISTING_SIZE pointer=0x{:x} size={} queries={} freeStack={}".format(pointer, measured_size, size_queries, origin))
                    if measured_size == 0xffffffffffffffff:
                        disable_trace("HeapSize-invalid-preexisting-pointer")
                    elif measured_size in (320, 336):
                        record = {"size": measured_size, "stack": [], "origin": "preexisting allocation; original allocation stack unavailable; HeapSize measured before free"}
                        live[pointer] = record
                except gdb.error as error:
                    print("HEAPSIZE_UNSUPPORTED pointer=0x{:x} {}".format(pointer, error))
                    disable_trace("unsupported-preexisting-size-call")
                finally:
                    diagnostic_call = False
                if not trace_active:
                    return False
        allocator_depth[owner] += 1
        try:
            AllocatorReturn(self.kind, owner, pointer, size, origin)
        except gdb.error as error:
            allocator_depth[owner] -= 1
            print("RETURN_BREAKPOINT_UNSUPPORTED {} {}".format(self.kind, error))
            disable_trace("unsupported-allocator-return")
        return False


class ShellTeardown(gdb.Breakpoint):
    def __init__(self):
        super().__init__("_ZN5ShellD1Ev")
        diagnostics.append(self)

    def stop(self):
        global teardown
        teardown = True
        print("SHELL_TEARDOWN pointer=0x{:x} live={} entries={}".format(register("rcx"), len(live), entry_count))
        return False


def export_address(name):
    expression = "(void*)'ntdll!{}'".format(name)
    address = int(gdb.parse_and_eval(expression))
    print("EXPORT {} address=0x{:x}".format(name, address))
    return address


class Bootstrap(gdb.Breakpoint):
    def __init__(self):
        super().__init__("_ZN5ShellD1Ev")
        diagnostics.append(self)

    def stop(self):
        global crt_heap
        global started
        global teardown
        self.enabled = False
        started = time.monotonic()
        teardown = True
        print("SHELL_TEARDOWN_BOOTSTRAP pointer=0x{:x}".format(register("rcx")))
        try:
            gdb.execute("set unwindonsignal on")
            crt_heap = int(gdb.parse_and_eval("((void* (*)()) _get_heap_handle)()"))
            print("CRT_HEAP identity=0x{:x}".format(crt_heap))
            AllocatorEntry(export_address("RtlAllocateHeap"), "allocate")
            AllocatorEntry(export_address("RtlReAllocateHeap"), "reallocate")
            AllocatorEntry(export_address("RtlFreeHeap"), "free")
        except gdb.error as error:
            print("BOOTSTRAP_UNSUPPORTED {}".format(error))
            disable_trace("unsupported-export-mapping")
        return False


Bootstrap()
try:
    gdb.execute("run")
    while gdb.selected_inferior().pid:
        gdb.execute("thread apply all bt 12")
        gdb.execute("info registers")
        gdb.execute("continue")
except gdb.error as error:
    print("CONTINUE_LIMITATION {}".format(error))
    disable_trace("unsupported-debugger-continue")
    if gdb.selected_inferior().pid:
        gdb.execute("continue")
