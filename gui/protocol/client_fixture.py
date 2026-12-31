"""Development-only client/engine wire fixtures; never an Evolver interpreter."""
import json
import math
from pathlib import Path
import re
import struct
import time

HEADER = struct.Struct('!4sHBBI')
CHUNK = struct.Struct('!QQQII')
CONTROL_MAX = 65536
CHUNK_MAX = 65536
GEOMETRY_MAX = 16 * 1024 * 1024
SESSION = '0123456789abcdef0123456789abcdef'
SCHEMA = json.loads(Path(__file__).with_name('schema.json').read_text(encoding='utf-8'))


class ProtocolError(ValueError):
    pass


def uint(value):
    if not isinstance(value, str) or not value.isascii() or not value.isdecimal():
        raise ProtocolError('ID must be a decimal string')
    n = int(value)
    if str(n) != value or n > 2**64 - 1:
        raise ProtocolError('noncanonical or overflowing ID')
    return n


def message(kind, sequence, **fields):
    result = dict(protocol_version=1, message_type=kind, session_id=SESSION,
                  sequence=str(sequence), payload={})
    result.update(fields)
    return result


def frame(msg):
    body = json.dumps(msg, ensure_ascii=False, separators=(',', ':'), allow_nan=False).encode()
    return HEADER.pack(b'EVG1', 1, 1, 0, len(body)) + body


def binary(sequence, generation, snapshot, index, count, data):
    body = CHUNK.pack(sequence, generation, snapshot, index, count) + data
    return HEADER.pack(b'EVG1', 1, 2, 0, len(body)) + body


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ProtocolError('duplicate key')
        result[key] = value
    return result


def validate_tree(value, depth=0, budget=None):
    if budget is None:
        budget = [2048]
    budget[0] -= 1
    if depth > 16 or budget[0] < 0:
        raise ProtocolError('JSON resource limit')
    if isinstance(value, (dict, list)) and depth >= 16:
        raise ProtocolError('JSON container nesting')
    if isinstance(value, str):
        if '\0' in value:
            raise ProtocolError('NUL')
        value.encode('utf-8', errors='strict')
    elif isinstance(value, dict):
        for k, v in value.items():
            validate_tree(k, depth + 1, budget)
            validate_tree(v, depth + 1, budget)
    elif isinstance(value, list):
        for v in value:
            validate_tree(v, depth + 1, budget)
    elif isinstance(value, float) and not math.isfinite(value):
        raise ProtocolError('nonfinite JSON number')


def validate_schema(value, schema=SCHEMA):
    """Only the schema subset used in this fixture's retained JSON Schema.
    Unknown keywords fail here so future schema edits cannot silently bypass it.
    """
    supported = {'$schema', '$id', '$comment', 'title', 'type', 'required', 'properties',
                 'additionalProperties', 'oneOf', 'const', 'pattern', 'enum',
                 'items', 'minItems', 'maxItems'}
    if set(schema) - supported:
        raise ProtocolError('unsupported fixture schema keyword')
    if 'const' in schema:
        expected = schema['const']
        numeric = isinstance(expected, (int, float)) and not isinstance(expected, bool)
        if value != expected or (numeric and (not isinstance(value, (int, float)) or isinstance(value, bool))) or (not numeric and type(value) is not type(expected)):
            raise ProtocolError('constant mismatch')
    classes = {'object': dict, 'array': list, 'string': str, 'number': (int, float), 'boolean': bool}
    if 'type' in schema:
        kind = schema['type']
        if not isinstance(value, classes[kind]) or (kind == 'number' and isinstance(value, bool)):
            raise ProtocolError('schema type')
    if 'pattern' in schema and re.fullmatch(schema['pattern'], value) is None:
        raise ProtocolError('schema pattern')
    if 'enum' in schema and value not in schema['enum']:
        raise ProtocolError('schema enum')
    if isinstance(value, list):
        if not schema.get('minItems', 0) <= len(value) <= schema.get('maxItems', len(value)):
            raise ProtocolError('schema array size')
        if 'items' in schema:
            for item in value:
                validate_schema(item, schema['items'])
    if isinstance(value, dict):
        if set(schema.get('required', [])) - set(value):
            raise ProtocolError('required field')
        for key, spec in schema.get('properties', {}).items():
            if key in value:
                validate_schema(value[key], spec)
    if 'oneOf' in schema:
        matched = 0
        for branch in schema['oneOf']:
            try:
                validate_schema(value, branch)
                matched += 1
            except ProtocolError:
                pass
        if matched != 1:
            raise ProtocolError('unknown family or family schema')


class Decoder:
    """Incremental, fail-closed client fixture with transactional geometry.

    No resynchronization. A bounded frame buffer and one bounded snapshot.
    Deadlines are absolute from first byte/begin, so slow drip cannot extend them.
    """
    def __init__(self, session=SESSION, now=time.monotonic):
        self.session = session
        self.now = now
        self.buffer = bytearray()
        self.expected = None
        self.sequence = 0
        self.generation = 1
        self.state_revision = 0
        self.geometry_revision = 0
        self.failed = False
        self.deadline = None
        self.pending = None
        self.visible = None

    def fail(self, reason):
        self.failed = True
        self.buffer.clear()
        self.pending = None
        self.visible = None  # a lost session cannot retain editable geometry
        raise ProtocolError(reason)

    def check_deadline(self):
        if self.failed:
            raise ProtocolError('terminal decoder')
        if self.deadline is not None and self.now() >= self.deadline:
            self.fail('frame timeout')
        if self.pending and self.now() >= self.pending['deadline']:
            self.fail('snapshot timeout')

    def feed(self, data):
        self.check_deadline()
        events = []
        # Slice by bytes needed; do not copy an unbounded coalesced read.
        data = memoryview(data)
        while data:
            if self.deadline is None:
                self.deadline = self.now() + 5
            needed = (HEADER.size if self.expected is None else self.expected[1]) - len(self.buffer)
            take = min(needed, len(data))
            self.buffer.extend(data[:take])
            data = data[take:]
            if self.expected is None and len(self.buffer) == HEADER.size:
                magic, version, kind, reserved, length = HEADER.unpack(self.buffer)
                if magic != b'EVG1' or version != 1 or reserved or kind not in (1, 2):
                    self.fail('header mismatch')
                if not (0 < length <= CONTROL_MAX if kind == 1 else 32 < length <= 32 + CHUNK_MAX):
                    self.fail('frame size')
                self.buffer.clear()
                self.expected = kind, length
            elif self.expected is not None and len(self.buffer) == self.expected[1]:
                kind, _ = self.expected
                body = bytes(self.buffer)
                self.buffer.clear()
                self.expected = None
                self.deadline = None
                try:
                    event = self.accept(kind, body)
                except (ValueError, UnicodeError, KeyError, TypeError, RecursionError, struct.error) as exc:
                    self.fail(str(exc))
                if event is not None:
                    events.append(event)
        return events

    def accept(self, kind, body):
        if kind == 2:
            sequence, generation, snapshot, index, count = CHUNK.unpack(body[:32])
            p = self.pending
            if not p or generation != self.generation or snapshot != p['id'] or count != p['count'] or index != len(p['chunks']):
                raise ProtocolError('stale, duplicate or out-of-order geometry')
            if p['size'] + len(body) - 32 > p['bytes']:
                raise ProtocolError('geometry overflow')
            p['chunks'].append(body[32:])
            p['size'] += len(body) - 32
            event = None
        else:
            event = json.loads(body.decode('utf-8'), object_pairs_hook=unique,
                               parse_constant=lambda _: (_ for _ in ()).throw(ProtocolError('nonfinite')))
            validate_tree(event)
            validate_schema(event)
            if isinstance(event['protocol_version'], bool) or event['protocol_version'] != 1 or event['session_id'] != self.session:
                raise ProtocolError('envelope mismatch')
            if not isinstance(event['payload'], dict) or not isinstance(event['message_type'], str):
                raise ProtocolError('envelope types')
            sequence = uint(event['sequence'])
            kind = event['message_type']
            if kind in ('hello', 'submit_input', 'prompt_reply', 'query_state',
                        'query_selection', 'cancel_request', 'shutdown'):
                raise ProtocolError('wrong engine-to-client direction')
            p = event['payload']
            if kind == 'capabilities':
                self.generation = 0 if p['state'] == 'NO_MODEL' else 1
            for key in ('request_id', 'execution_id', 'model_generation', 'state_revision', 'geometry_revision', 'snapshot_id', 'prompt_id'):
                if key in event:
                    uint(event[key])
            for key in ('chunk_count', 'byte_count', 'chunk_index'):
                if key in p:
                    uint(p[key])
            if 'text' in p and len(p['text'].encode('utf-8')) > 16384:
                raise ProtocolError('text byte limit')
            if kind in ('geometry_begin', 'geometry_end', 'state_invalidated', 'state_snapshot'):
                generation = uint(event['model_generation'])
                if kind == 'state_invalidated' and p['reason'] == 'model_replaced' and generation == self.generation + 1:
                    self.generation = generation
                    self.pending = self.visible = None
                    self.state_revision = self.geometry_revision = 0
                if generation != self.generation:
                    raise ProtocolError('stale generation')
                revision = uint(event['state_revision'])
                if revision < self.state_revision:
                    raise ProtocolError('stale state revision')
                self.state_revision = revision
            if kind == 'geometry_begin':
                if self.pending:
                    raise ProtocolError('overlapping geometry')
                count, size = uint(p['chunk_count']), uint(p['byte_count'])
                if not 1 <= count <= GEOMETRY_MAX // CHUNK_MAX or not count <= size <= min(GEOMETRY_MAX, count * CHUNK_MAX):
                    raise ProtocolError('snapshot limit')
                self.pending = dict(id=uint(event['snapshot_id']), count=count, bytes=size,
                                    chunks=[], size=0, deadline=self.now() + 10,
                                    state=uint(event['state_revision']), geometry=uint(event['geometry_revision']))
                if self.pending['geometry'] <= self.geometry_revision:
                    raise ProtocolError('stale geometry revision')
            elif kind == 'geometry_end':
                pending = self.pending
                if not pending or uint(event['snapshot_id']) != pending['id'] or len(pending['chunks']) != pending['count'] or pending['size'] != pending['bytes']:
                    raise ProtocolError('incomplete geometry')
                if uint(event['state_revision']) != pending['state'] or uint(event['geometry_revision']) != pending['geometry']:
                    raise ProtocolError('revision mismatch')
                self.visible = b''.join(pending['chunks'])
                self.geometry_revision = pending['geometry']
                self.pending = None
            elif kind == 'state_invalidated':
                self.visible = None
                self.pending = None
        if sequence != self.sequence + 1:
            raise ProtocolError('sequence mismatch')
        self.sequence = sequence
        return event

    def eof(self):
        if self.buffer or self.expected is not None or self.pending:
            self.fail('truncated transport/snapshot')
        self.visible = None
        self.failed = True
