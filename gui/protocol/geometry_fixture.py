"""Reader for the v2/v3 geometry snapshot encodings.

Development fixture only; it is never an Evolver renderer and never a second
numerical geometry implementation. It decodes exactly what the engine's
`src/geomsnap.c` writes so the tests can assert on real captured primitives.

Layout (all integers and floats big-endian, floats IEEE binary64):

  header, 64 bytes
     0  char[8]  "EVGEOMS2"
     8  u32      header_bytes (64)
    12  u32      space_dimension        SDIM at capture
    16  u32      coordinates_emitted    components written per point
    20  u32      flags                  GEOM_F_* bits
    24  u32      edge_record_bytes (88)
    28  u32      facet_record_bytes (240)
    32  u32      edge_count
    36  u32      facet_count
    40  u32      edge_section_offset
    44  u32      facet_section_offset
    48  u32      dropped_nonfinite
    52  u32      reserved
    56  u64      reserved

  edge record, 88 bytes
    2 x [3 x f64 point, u64 vertex_id], then
    u64 edge_id, u32 ecolor, u32 etype, u32 flags, i32 transform_index

  facet record, 240 bytes
    3 x [3 x f64 point, 3 x f64 normal, u64 vertex_id, u32 ecolor, u32 etype,
         u64 edge_id], then
    u64 facet_id, u32 color, u32 backcolor, u32 flags, i32 transform_index

`evolver-primitives-v2` (phase 17, D-056) differs from v1 only in the facet
record: each corner also carries the packed source ID of the facet edge leaving
it, which is what the screen backend picks a wireframe edge by. Every record
size is declared in the manifest and repeated in the header, so a reader
validates the sizes it was told and rejects a layout it cannot decode instead
of misreading one.

V3 uses EVGEOMS3 and 256-byte facets: v2 followed by two u64 fields, the
constraint number plus one and reserved zero. Tagged facets carry no model
identities and are separated into constraint_facets before selection checks.
"""
import math
import struct

MAGIC = b'EVGEOMS2'
HEADER_BYTES = 64
EDGE_BYTES = 88
FACET_BYTES = 240

F_TRUNCATED = 0x1
F_COPIES = 0x2
F_TORUS = 0x4
F_CLIP = 0x8
F_SLICE = 0x10
F_SIMPLIFIED = 0x20

_HEADER = struct.Struct('!8s12IQ')
_EDGE = struct.Struct('!3dQ3dQQIIIi')
_FACET = struct.Struct('!' + '3d3dQIIQ' * 3 + 'QIIIi')


class GeometryError(ValueError):
    pass


class Edge:
    __slots__ = ('points', 'vertex_ids', 'edge_id', 'ecolor', 'etype', 'flags',
                 'transform_index')


class Facet:
    __slots__ = ('points', 'normals', 'vertex_ids', 'ecolors', 'etypes',
                 'edge_ids', 'facet_id', 'color', 'backcolor', 'flags',
                 'transform_index','constraint_number')


class Snapshot:
    def __init__(self, data):
        if len(data) < HEADER_BYTES:
            raise GeometryError('snapshot shorter than its header')
        (magic, header_bytes, self.space_dimension, self.coordinates_emitted,
         self.flags, edge_bytes, facet_bytes, edge_count, facet_count,
         edge_offset, facet_offset, self.dropped, _pad, _reserved) = \
            _HEADER.unpack(data[:HEADER_BYTES])
        constraints=magic==b'EVGEOMS3'
        if magic != MAGIC and not constraints:
            raise GeometryError('bad snapshot magic')
        if header_bytes != HEADER_BYTES:
            raise GeometryError('unexpected header size')
        if edge_bytes != EDGE_BYTES or facet_bytes != (256 if constraints else FACET_BYTES):
            raise GeometryError('unexpected record size')
        if edge_offset != HEADER_BYTES:
            raise GeometryError('edge section must follow the header')
        if facet_offset != HEADER_BYTES + edge_count * EDGE_BYTES:
            raise GeometryError('facet section offset does not follow the edges')
        if len(data) != facet_offset + facet_count * facet_bytes:
            raise GeometryError('snapshot size does not match its counts')
        if not 1 <= self.space_dimension <= 8:
            raise GeometryError('implausible space dimension')
        if self.coordinates_emitted != min(self.space_dimension, 3):
            raise GeometryError('coordinates_emitted disagrees with the dimension')
        self.edges = [self._edge(data, edge_offset + i * EDGE_BYTES)
                      for i in range(edge_count)]
        self.facets = [self._facet(data, facet_offset + i * facet_bytes)
                       for i in range(facet_count)]
        self.constraint_facets=[]
        if constraints:
            for i,f in enumerate(self.facets):
                number,reserved=struct.unpack('!QQ',data[facet_offset+i*facet_bytes+240:facet_offset+(i+1)*facet_bytes])
                if reserved:raise GeometryError('invalid constraint tag padding')
                f.constraint_number=number-1
                if number:
                    if f.facet_id or any(f.vertex_ids) or any(f.edge_ids):raise GeometryError('constraint has model identity')
                    self.constraint_facets.append(f)
            self.facets=[f for f in self.facets if f.constraint_number<0]

    def _edge(self, data, at):
        f = _EDGE.unpack(data[at:at + EDGE_BYTES])
        e = Edge()
        e.points = (tuple(f[0:3]), tuple(f[4:7]))
        e.vertex_ids = (f[3], f[7])
        e.edge_id, e.ecolor, e.etype, e.flags = f[8], f[9], f[10], f[11]
        e.transform_index = f[12]
        return e

    def _facet(self, data, at):
        f = _FACET.unpack(data[at:at + FACET_BYTES])
        t = Facet()
        t.constraint_number=-1
        t.points = tuple(tuple(f[i * 10:i * 10 + 3]) for i in range(3))
        t.normals = tuple(tuple(f[i * 10 + 3:i * 10 + 6]) for i in range(3))
        t.vertex_ids = tuple(f[i * 10 + 6] for i in range(3))
        t.ecolors = tuple(f[i * 10 + 7] for i in range(3))
        t.etypes = tuple(f[i * 10 + 8] for i in range(3))
        t.edge_ids = tuple(f[i * 10 + 9] for i in range(3))
        t.facet_id, t.color, t.backcolor, t.flags = f[30], f[31], f[32], f[33]
        t.transform_index = f[34]
        return t

    def coordinates(self):
        for e in self.edges:
            for point in e.points:
                yield point
        for t in self.facets + self.constraint_facets:
            for point in t.points:
                yield point

    def check_finite(self):
        """Every published coordinate must be finite; geomsnap.c drops the
        primitive and counts it instead of emitting NaN or an infinity."""
        for point in self.coordinates():
            for value in point:
                if not math.isfinite(value):
                    raise GeometryError('non-finite published coordinate')

    def bounds(self):
        points = list(self.coordinates())
        if not points:
            return None
        return [(min(p[k] for p in points), max(p[k] for p in points))
                for k in range(3)]

    def source_ids(self):
        return {t.facet_id for t in self.facets} | {e.edge_id for e in self.edges}

    def transform_indices(self):
        return {t.transform_index for t in self.facets} | \
               {e.transform_index for e in self.edges}
