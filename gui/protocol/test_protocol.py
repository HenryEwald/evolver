"""Adversarial native C engine / client fixtures. stdlib only, bounded waits."""
import contextlib
import json
from pathlib import Path
import random
import socket
import subprocess
import sys
import threading
import time
import unittest

from client_fixture import (CHUNK_MAX, CONTROL_MAX, Decoder, HEADER, SESSION,
                            ProtocolError, binary, frame, message)

ENGINE = str(Path(sys.argv.pop(1)).resolve())


class Peer:
    def __init__(self, scenario='echo', session=SESSION):
        self.session = session
        self.listener = socket.socket()
        self.listener.bind(('127.0.0.1', 0))
        self.listener.listen(1)
        self.listener.settimeout(4)
        self.process = subprocess.Popen([ENGINE, str(self.listener.getsockname()[1]), session, scenario],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.output = [bytearray(), bytearray()]
        self.dropped = [0, 0]
        self.threads = []
        for index, (stream, target) in enumerate(zip((self.process.stdout, self.process.stderr), self.output)):
            def drain(stream=stream, target=target, index=index):
                for block in iter(lambda: stream.read(4096), b''):
                    keep = min(len(block), 2 * 1024 * 1024 - len(target))
                    target.extend(block[:keep])
                    self.dropped[index] += len(block) - keep
            thread = threading.Thread(target=drain, daemon=True)
            thread.start()
            self.threads.append(thread)
        self.socket, _ = self.listener.accept()
        self.socket.settimeout(4)
        self.decoder = Decoder(session=session)
        self.events = []

    def send(self, data, fragmented=False):
        if fragmented:
            # All boundaries, including UTF-8 code points and length prefix.
            for byte in data:
                self.socket.sendall(bytes([byte]))
        else:
            self.socket.sendall(data)

    def event(self):
        while not self.events:
            data = self.socket.recv(997)
            if not data:
                raise AssertionError('unexpected EOF')
            self.events.extend(self.decoder.feed(data))
        return self.events.pop(0)

    def hello(self):
        self.send(frame(message('hello', 1, session_id=self.session, payload=dict(role='client', versions=[1]))), True)
        assert self.event()['message_type'] == 'capabilities'

    def close(self):
        self.socket.close()
        self.listener.close()
        try:
            self.process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=2)
            raise AssertionError('fixture hung')
        finally:
            for thread in self.threads:
                thread.join(timeout=2)
            self.process.stdout.close()
            self.process.stderr.close()


@contextlib.contextmanager
def peer(scenario='echo', session=SESSION):
    p = Peer(scenario, session)
    try:
        yield p
    finally:
        p.close()


def submit(seq=2, text='α soap 🫧 C:/模型 with spaces/cube.fe', request='1', generation='1', index='0', final=True):
    return message('submit_input', seq, request_id=request, model_generation=generation,
                   payload=dict(input_context='main', text=text, chunk_index=index, final=final))


class NativeTransport(unittest.TestCase):
    def invalid(self, data, negotiate=False):
        with peer() as p:
            if negotiate:
                p.hello()
            p.send(data)
            # Terminal error may close with or without a framed protocol_error.
            while p.socket.recv(4096):
                pass
        self.assertEqual(p.process.returncode, 3)

    def test_fragmentation_unicode_and_coalescing(self):
        with peer() as p:
            p.hello()
            text = 'α模型🫧' * 200
            p.send(frame(submit(text=text)), True)
            self.assertEqual(p.event()['message_type'], 'command_started')
            self.assertEqual(p.event()['payload']['text'], text)
            p.send(frame(submit(3, 'second', request='2')) + frame(message('shutdown', 4)))
            self.assertEqual(p.event()['message_type'], 'command_started')
            self.assertEqual(p.event()['payload']['text'], 'second')
            self.assertEqual(p.event()['message_type'], 'shutdown_ack')
        self.assertEqual(p.process.returncode, 0)

    def test_unicode_surrogate_pair_encoding_roundtrip(self):
        with peer() as p:
            p.hello()
            msg = submit(text='🫧模型\\"\n\t')
            body = json.dumps(msg, ensure_ascii=True).encode()
            p.send(HEADER.pack(b'EVG1', 1, 1, 0, len(body)) + body, True)
            p.event()
            self.assertEqual(p.event()['payload']['text'], msg['payload']['text'])
            p.send(frame(message('shutdown', 3)))
            p.event()
        self.assertEqual(p.process.returncode, 0)

    def test_input_chunks_and_repeated_prompt(self):
        with peer('prompt') as p:
            p.hello()
            p.send(frame(submit(text='start ', final=False)) + frame(submit(3, 'end', index='1')))
            p.event()
            needed = p.event()
            self.assertEqual(needed['prompt_id'], '1')
            reply = message('prompt_reply', 4, request_id='1', execution_id='1', model_generation='1',
                            prompt_id='1', payload=dict(input_context='value', text='🫧 1.25'))
            p.send(frame(reply), True)
            self.assertEqual(p.event()['payload']['text'], '🫧 1.25')
            p.send(frame(submit(5, request='2')))
            p.event()
            self.assertEqual(p.event()['prompt_id'], '2')
            reply.update(sequence='6', request_id='2', execution_id='2')  # stale prompt 1
            p.send(frame(reply))
            self.assertEqual(p.event()['payload']['code'], 'stale_prompt')
        self.assertEqual(p.process.returncode, 3)

    def test_cancellation_bypasses_running_command(self):
        for scenario in ('hold', 'prompt'):
            with self.subTest(scenario=scenario), peer(scenario) as p:
                p.hello()
                p.send(frame(submit()))
                p.event()
                if scenario == 'prompt':
                    p.event()
                start = time.monotonic()
                p.send(frame(message('cancel_request', 3, request_id='1', execution_id='1', model_generation='1')))
                self.assertEqual(p.event()['payload']['status'], 'observed')
                self.assertEqual(p.event()['payload']['outcome'], 'cancelled')
                self.assertLess(time.monotonic() - start, 2)
                p.send(frame(message('shutdown', 4)))
                p.event()
            self.assertEqual(p.process.returncode, 0)

    def test_busy_and_stale_ids(self):
        cases = [submit(generation='0'), submit(request='0'), submit(index='1'),
                 submit(request='18446744073709551616'), submit(request='01'),
                 message('command_finished', 2), message('cancel_request', 2, request_id='1', execution_id='1', model_generation='1')]
        for msg in cases:
            with self.subTest(msg=msg):
                self.invalid(frame(msg), True)
        with peer('hold') as p:
            p.hello()
            p.send(frame(submit()))
            p.event()
            p.send(frame(submit(3, request='2')))
            self.assertEqual(p.event()['payload']['code'], 'invalid_input_or_busy')
        self.assertEqual(p.process.returncode, 3)

    def test_mismatch_session_sequence(self):
        for mutation in [dict(protocol_version=2), dict(session_id='f' * 32), dict(sequence='2'),
                         dict(payload=dict(role='client', versions=[2]))]:
            msg = message('hello', 1, payload=dict(role='client', versions=[1]))
            msg.update(mutation)
            self.invalid(frame(msg))

    def test_header_limits_and_malformed_json(self):
        for kind, n in [(1, 0), (1, CONTROL_MAX + 1), (1, 2**32 - 1), (2, 32), (2, CHUNK_MAX + 33)]:
            self.invalid(HEADER.pack(b'EVG1', 1, kind, 0, n))
        for h in [HEADER.pack(b'EVG2', 1, 1, 0, 2), HEADER.pack(b'EVG1', 2, 1, 0, 2),
                  HEADER.pack(b'EVG1', 1, 3, 0, 2), HEADER.pack(b'EVG1', 1, 1, 1, 2)]:
            self.invalid(h)
        good = json.dumps(message('hello', 1, payload=dict(role='client', versions=[1]))).encode()
        bad = [b'{', good + b'{}', good.replace(b'"protocol_version": 1', b'"protocol_version": 01'),
               good.replace(b'"protocol_version": 1', b'"protocol_version": 1e999'),
               good.replace(b'"hello"', b'"hello\\u0000junk"'),
               good.replace(b'"hello"', b'"\\ud800"'), good.replace(b'"hello"', b'"\xc0\xaf"'),
               good.replace(b'"hello"', b'"\xed\xa0\x80"'),
               good.replace(b'"protocol_version": 1', b'"protocol_version": 1, "protocol_version": 1'),
               b'[' * 18 + b'0' + b']' * 18]
        for body in bad:
            with self.subTest(body=body[:80]):
                self.invalid(HEADER.pack(b'EVG1', 1, 1, 0, len(body)) + body)

    def test_json_nesting_and_token_budget(self):
        with peer() as p:
            msg = message('hello', 1, payload=dict(role='client', versions=[1]))
            # root + payload + 14 arrays = 16 containers; scalar at level 16.
            nested = 0
            for _ in range(14):
                nested = [nested]
            msg['payload']['extension'] = nested
            p.send(frame(msg))
            self.assertEqual(p.event()['message_type'], 'capabilities')
        self.assertEqual(p.process.returncode, 0)
        msg['payload']['extension'] = [nested]
        self.invalid(frame(msg))
        msg['payload']['extension'] = [0] * 2048
        self.invalid(frame(msg))

    def test_disconnect_at_every_frame_offset(self):
        data = frame(message('hello', 1, payload=dict(role='client', versions=[1])))
        # Decoder fragments are tested at every offset; native EOF at representative offsets.
        for offset in [0, 1, 4, 8, 11, 12, 13, len(data) - 1]:
            with self.subTest(offset=offset), peer() as p:
                p.send(data[:offset])
                p.socket.shutdown(socket.SHUT_WR)
                while p.socket.recv(4096):
                    pass
            self.assertEqual(p.process.returncode, 0 if offset == 0 else 3)
        with peer('hold') as p:
            p.hello()
            p.send(frame(submit()))
            p.event()
        self.assertEqual(p.process.returncode, 0)  # boundary EOF still invalidates session

    def test_disconnect_recovery_uses_new_session(self):
        with peer() as old:
            old.hello()
            old.send(b'EVG1')
        self.assertEqual(old.process.returncode, 3)
        with peer(session='f' * 32) as new:
            new.hello()
            msg = submit()
            msg['session_id'] = 'f' * 32
            new.send(frame(msg))
            new.event()
            self.assertEqual(new.event()['payload']['outcome'], 'ok')
            new.send(frame(submit(3, request='2')))  # old session cannot retarget IDs
            self.assertEqual(new.event()['payload']['code'], 'stale_session_or_sequence')
        self.assertEqual(new.process.returncode, 3)

    def test_stalled_partial_read_is_bounded(self):
        with peer() as p:
            p.send(b'E')
            self.assertEqual(p.socket.recv(1), b'')
        self.assertEqual(p.process.returncode, 3)

    def test_slow_drip_does_not_extend_frame_deadline(self):
        with peer() as p:
            data = frame(message('hello', 1, payload=dict(role='client', versions=[1])))
            p.send(data[:1])
            for index in range(1, 7):
                time.sleep(0.9)
                p.send(data[index:index + 1])
            self.assertEqual(p.socket.recv(4096), b'')
        self.assertEqual(p.process.returncode, 3)

    def test_exact_control_input_limits_and_queue_bound(self):
        with peer() as p:
            hello = frame(message('hello', 1, payload=dict(role='client', versions=[1])))
            body = hello[12:] + b' ' * (CONTROL_MAX - len(hello[12:]))
            p.send(HEADER.pack(b'EVG1', 1, 1, 0, CONTROL_MAX) + body)
            p.event()
            for index in range(64):
                p.send(frame(submit(index + 2, 'a' * 16384, index=str(index), final=index == 63)))
            self.assertEqual(p.event()['message_type'], 'command_started')
            self.assertEqual(p.event()['payload']['outcome'], 'ok')
            p.send(frame(message('shutdown', 66)))
            p.event()
        self.assertEqual(p.process.returncode, 0)
        self.invalid(frame(submit(text='a' * 16385)), True)
        with peer() as p:
            p.hello()
            p.send(frame(submit(text='one', final=False)))
            p.send(frame(submit(3, 'two', request='2', index='1')))
            self.assertEqual(p.event()['message_type'], 'protocol_error')
        self.assertEqual(p.process.returncode, 3)

    def test_interleaved_transcript_drains_separately(self):
        with peer('transcript') as p:
            p.hello()
            p.send(frame(submit()))
            p.event()
            self.assertEqual(p.event()['payload']['outcome'], 'ok')
            p.send(frame(message('shutdown', 3)))
            p.event()
        self.assertEqual(p.process.returncode, 0)
        self.assertGreater(len(p.output[0]), 65536)
        self.assertGreater(len(p.output[1]), 65536)
        self.assertIn(b'EVG1 {not control}', p.output[0])
        self.assertIn(b'EVG1 {not control}', p.output[1])


def geometry(kind, seq, **payload):
    if kind == 'geometry_begin':
        payload.setdefault('encoding', 'opaque-v1')
    return message(kind, seq, model_generation='1', state_revision='7', geometry_revision='9',
                   snapshot_id='4', payload=payload)


def diagnostic(seq, text='α🫧'):
    return message('diagnostic', seq, request_id='0', execution_id='0', model_generation='1',
                   payload=dict(severity='warning', code='fixture', text=text))


class ClientTransport(unittest.TestCase):
    def test_every_split_unicode_coalesced_geometry_and_output(self):
        start = frame(geometry('geometry_begin', 1, chunk_count='2', byte_count='6', encoding='opaque-v1'))
        output = frame(diagnostic(3, '🫧 warning'))
        wire = start + binary(2, 1, 4, 0, 2, b'abc') + output + binary(4, 1, 4, 1, 2, b'def') + frame(geometry('geometry_end', 5))
        for offset in range(len(wire) + 1):
            decoder = Decoder()
            decoder.feed(wire[:offset])
            decoder.feed(wire[offset:])
            self.assertEqual(decoder.visible, b'abcdef')
        rng = random.Random(4)
        for _ in range(20):
            decoder = Decoder()
            offset = 0
            while offset < len(wire):
                n = rng.randint(1, 97)
                decoder.feed(wire[offset:offset + n])
                offset += n
            self.assertEqual(decoder.visible, b'abcdef')

    def test_partial_geometry_never_published(self):
        begin = frame(geometry('geometry_begin', 1, chunk_count='2', byte_count='6'))
        decoder = Decoder()
        decoder.feed(begin + binary(2, 1, 4, 0, 2, b'abc'))
        self.assertIsNone(decoder.visible)
        with self.assertRaises(ProtocolError):
            decoder.eof()
        self.assertIsNone(decoder.pending)
        cases = [binary(2, 0, 4, 0, 2, b'abc'), binary(2, 1, 5, 0, 2, b'abc'),
                 binary(2, 1, 4, 1, 2, b'abc'), binary(2, 1, 4, 0, 3, b'abc'),
                 binary(2, 1, 4, 0, 2, b'too much'), frame(geometry('geometry_end', 2)),
                 binary(3, 1, 4, 0, 2, b'abc')]
        for bad in cases:
            decoder = Decoder()
            decoder.feed(begin)
            with self.assertRaises(ProtocolError):
                decoder.feed(bad)
            self.assertIsNone(decoder.visible)
            self.assertIsNone(decoder.pending)

    def test_duplicate_chunk_bad_end_and_invalidation(self):
        begin = frame(geometry('geometry_begin', 1, chunk_count='1', byte_count='3'))
        for end in [binary(3, 1, 4, 0, 1, b'abc'), frame(geometry('geometry_end', 3, unused=True)).replace(b'"9"', b'"8"')]:
            decoder = Decoder()
            decoder.feed(begin + binary(2, 1, 4, 0, 1, b'abc'))
            with self.assertRaises(ProtocolError):
                decoder.feed(end)
        decoder = Decoder()
        decoder.feed(begin + frame(message('state_invalidated', 2, model_generation='1', state_revision='8', payload=dict(reason='mutation'))))
        self.assertIsNone(decoder.pending)

    def test_absolute_deadlines_and_all_truncations(self):
        clock = [0]
        decoder = Decoder(now=lambda: clock[0])
        decoder.feed(b'E')
        clock[0] = 4
        decoder.feed(b'V')
        clock[0] = 5
        with self.assertRaises(ProtocolError):
            decoder.check_deadline()
        clock[0] = 0
        decoder = Decoder(now=lambda: clock[0])
        decoder.feed(frame(geometry('geometry_begin', 1, chunk_count='1', byte_count='1')))
        clock[0] = 10
        with self.assertRaises(ProtocolError):
            decoder.check_deadline()
        data = frame(diagnostic(1))
        for offset in range(1, len(data)):
            decoder = Decoder()
            decoder.feed(data[:offset])
            with self.assertRaises(ProtocolError):
                decoder.eof()

    def test_client_limits_mismatch_and_fail_closed(self):
        for wire in [HEADER.pack(b'EVG1', 1, 1, 0, CONTROL_MAX + 1),
                     HEADER.pack(b'EVG1', 1, 2, 0, CHUNK_MAX + 33),
                     frame(geometry('geometry_begin', 1, chunk_count='257', byte_count='1')),
                     frame(geometry('geometry_begin', 1, chunk_count='256', byte_count=str(16 * 1024 * 1024 + 1))),
                     frame(message('diagnostic', 1, session_id='f' * 32)),
                     frame(message('diagnostic', 2)), b'EVG2' + b'\0' * 8]:
            decoder = Decoder()
            with self.assertRaises(ProtocolError):
                decoder.feed(wire)
            with self.assertRaises(ProtocolError):
                decoder.feed(frame(message('diagnostic', 1)))

    def test_full_geometry_bound_and_generation_replacement(self):
        decoder = Decoder()
        decoder.feed(frame(geometry('geometry_begin', 1, chunk_count='256', byte_count=str(16 * 1024 * 1024))))
        for index in range(256):
            decoder.feed(binary(index + 2, 1, 4, index, 256, b'x' * CHUNK_MAX))
            self.assertIsNone(decoder.visible)
        decoder.feed(frame(geometry('geometry_end', 258)))
        self.assertEqual(len(decoder.visible), 16 * 1024 * 1024)
        decoder.feed(frame(message('state_invalidated', 259, model_generation='2', state_revision='0', payload=dict(reason='model_replaced'))))
        self.assertIsNone(decoder.visible)
        self.assertEqual(decoder.generation, 2)
        with self.assertRaises(ProtocolError):
            decoder.feed(frame(geometry('geometry_begin', 260, chunk_count='1', byte_count='1')))

    def test_malformed_client_messages_and_unknown_family(self):
        good = frame(diagnostic(1))[12:]
        for body in [good + b'{}', good.replace(b'"protocol_version":1', b'"protocol_version":01'),
                     good.replace(b'"protocol_version":1', b'"protocol_version":1e999'),
                     good.replace(b'"diagnostic"', b'"unknown"'),
                     good.replace(b'"warning"', b'"\\ud800"'),
                     good.replace(b'"warning"', b'"\\u0000"'),
                     good.replace(b'"protocol_version":1', b'"protocol_version":1,"protocol_version":1'),
                     good.replace(b'"warning"', b'"\xc0\xaf"')]:
            with self.subTest(body=body):
                decoder = Decoder()
                with self.assertRaises(ProtocolError):
                    decoder.feed(HEADER.pack(b'EVG1', 1, 1, 0, len(body)) + body)
        incompatible = message('capabilities', 1, payload=dict(selected_version=2,
                               role='engine', state='NO_MODEL', build='malicious', features=[]))
        for msg in [incompatible, submit(seq=1), message('cancel_ack', 1,
                    request_id='1', execution_id='1', model_generation='1', payload=dict(status='received'))]:
            with self.assertRaises(ProtocolError):
                Decoder().feed(frame(msg))

    def test_client_json_resource_budget(self):
        msg = diagnostic(1)
        nested = 0
        for _ in range(14):
            nested = [nested]
        msg['payload']['extension'] = nested
        Decoder().feed(frame(msg))
        for invalid in [[nested], [0] * 2048]:
            msg['payload']['extension'] = invalid
            with self.assertRaises(ProtocolError):
                Decoder().feed(frame(msg))


if __name__ == '__main__':
    unittest.main(verbosity=2)
