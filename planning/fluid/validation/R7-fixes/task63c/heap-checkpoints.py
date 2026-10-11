import gdb


checkpoints = []


def inspect_heap(label):
    pointer = int(gdb.parse_and_eval("$rcx"))
    print("CHECKPOINT {} rcx=0x{:x}".format(label, pointer))
    gdb.execute("bt 10")
    try:
        process_heap = gdb.parse_and_eval("((void* (*)()) GetProcessHeap)()")
        crt_heap = gdb.parse_and_eval("((void* (*)()) _get_heap_handle)()")
        print("HEAP_IDENTITIES {} process=0x{:x} crt=0x{:x}".format(label, int(process_heap), int(crt_heap)))
        for kind, heap in (("process", process_heap), ("CRT", crt_heap)):
            expression = "((int (*)(void*, unsigned long, void*)) HeapValidate)((void*){}, 0, (void*)0)".format(int(heap))
            valid = int(gdb.parse_and_eval(expression))
            print("HEAP_VALIDATE {} kind={} heap=0x{:x} valid={}".format(label, kind, int(heap), valid))
            if not valid:
                for checkpoint in checkpoints:
                    checkpoint.enabled = False
                print("FIRST_INVALID_HEAP {} kind={} checkpoints disabled".format(label, kind))
                return True
    except gdb.error as error:
        print("HEAP_VALIDATE_UNSUPPORTED {} {}".format(label, error))
    return False


class VerifyReturn(gdb.FinishBreakpoint):
    def __init__(self):
        super().__init__(gdb.newest_frame(), internal=True)
        checkpoints.append(self)

    def stop(self):
        return inspect_heap("verifyDisplayEntry return")


class HeapCheckpoint(gdb.Breakpoint):
    def __init__(self, location, label):
        super().__init__(location)
        self.label = label
        checkpoints.append(self)

    def stop(self):
        if self.label == "verifyDisplayEntry entry":
            VerifyReturn()
        return inspect_heap(self.label)


HeapCheckpoint("verifyDisplayEntry(Shell&, Engine&, QString const&, QString const&)", "verifyDisplayEntry entry")
HeapCheckpoint("_ZN5ShellD1Ev", "Shell destructor entry")
HeapCheckpoint("_ZN14QPlainTextEditD1Ev", "QPlainTextEdit destructor entry")
gdb.execute("run")
while gdb.selected_inferior().pid:
    gdb.execute("thread apply all bt 12")
    gdb.execute("info registers")
    gdb.execute("continue")
