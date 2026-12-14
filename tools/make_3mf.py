"""Pack the case STLs into one 3MF, laid out on a 256 mm build plate in print orientation.

Usage: python3 tools/make_3mf.py   (run from the repo root, after exporting the STLs)
"""
import struct, zipfile, datetime
from xml.sax.saxutils import escape

DESIGNER = "Anup Khanal (comwiz756@gmail.com)"
PARTS = [  # (file, name, x, y): where the part's min corner goes on the plate
    ("case/stl/khari-front.stl", "Khari front shell", 8, 8),
    ("case/stl/khari-back.stl", "Khari back", 8, 104),
    ("case/stl/khari-stand.stl", "Khari stand", 160, 8),
]

def load(path):
    d = open(path, "rb").read()
    n = struct.unpack("<I", d[80:84])[0]
    verts, index, tris = [], {}, []
    for i in range(n):
        t = []
        for j in range(3):
            o = 84 + i * 50 + 12 + j * 12
            v = struct.unpack("<3f", d[o:o + 12])
            if v not in index:
                index[v] = len(verts); verts.append(v)
            t.append(index[v])
        if len(set(t)) == 3: tris.append(t)
    return verts, tris

objects, items = [], []
for oid, (path, name, px, py) in enumerate(PARTS, start=1):
    verts, tris = load(path)
    mn = [min(v[k] for v in verts) for k in range(3)]
    dx, dy, dz = px - mn[0], py - mn[1], -mn[2]
    vx = "".join(f'<vertex x="{v[0]+dx:.4f}" y="{v[1]+dy:.4f}" z="{v[2]+dz:.4f}"/>' for v in verts)
    tx = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in tris)
    objects.append(f'<object id="{oid}" name="{escape(name)}" type="model"><mesh><vertices>{vx}</vertices><triangles>{tx}</triangles></mesh></object>')
    items.append(f'<item objectid="{oid}"/>')

meta = {
    "Title": "Khari case and desk stand",
    "Designer": DESIGNER,
    "Description": "Case and open-frame desk stand for the Guition JC8048W550C 5-inch ESP32-S3 display "
                   "(Khari macro pad). Front shell face down, back outer face down, stand on its side; no supports. "
                   "Assemble with 4 x M3x12 screws. https://github.com/anup-khanal/khari",
    "Copyright": f"Copyright {datetime.date.today().year} {DESIGNER}",
    "LicenseTerms": "GPL-3.0",
    "CreationDate": datetime.date.today().isoformat(),
    "Application": "OpenSCAD (khari_case.scad)",
}
mx = "".join(f'<metadata name="{k}">{escape(v)}</metadata>' for k, v in meta.items())
model = ('<?xml version="1.0" encoding="UTF-8"?>\n'
         '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
         f'{mx}<resources>{"".join(objects)}</resources><build>{"".join(items)}</build></model>')
types = ('<?xml version="1.0" encoding="UTF-8"?>\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
         '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
         '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
rels = ('<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
out = "case/khari-case.3mf"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("[Content_Types].xml", types)
    z.writestr("_rels/.rels", rels)
    z.writestr("3D/3dmodel.model", model)
print("wrote", out)
