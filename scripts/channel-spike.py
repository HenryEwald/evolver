from pathlib import Path
root = Path(__file__).resolve().parents[1]

def datafile(kind, count=96, angle=60, gap=None):
    ellipse = kind == 'ellipse'
    pc = '(x-maximum(minimum(x,lf),-lf))'
    rho = f'sqrt({pc}^2+y^2+eps2)'
    if ellipse:
        level = 'b_e*(1-sqrt((x/a_e)^2+(y/b_e)^2+eps2))'
        norm = 'sqrt(x^2/a_e^4+y^2/b_e^4+eps2)'
        nx, ny = f'(x/a_e^2/{norm})', f'(y/b_e^2/{norm})'
    elif kind == 'stadium':
        level, nx, ny = f're-{rho}', f'({pc}/{rho})', f'(y/{rho})'
    else:
        phi = '((atan2(y,x)<atan2(re,lf))?atan2(y,x)+2*pi:atan2(y,x))'
        left, right = 'sqrt((x+lf)^2+y^2+eps2)', 'sqrt((x-lf)^2+y^2+eps2)'
        def sectors(top, capleft, bottom, capright):
            return f'({phi}<pi-atan2(re,lf)?({top}):({phi}<pi+atan2(re,lf)?({capleft}):({phi}<2*pi-atan2(re,lf)?({bottom}):({capright}))))'
        level = sectors('re-y', f're-{left}', 're+y', f're-{right}')
        nx = sectors('0', f'(x+lf)/{left}', '0', f'(x-lf)/{right}')
        ny = sectors('1', f'y/{left}', '-1', f'y/{right}')
    text = f'''// Task 2 spike: {kind} prism, z axis; perimeter 2*pi, zero gravity.
// Stored contact edges follow the missing wall boundary: bottom CCW, top CW.
// Free fan faces point out of the liquid and use negative contact edges.
// Energy uses -cos(th)*G*t; content uses -G*t since Evolver orients content
// from the adjacent free face, reversing the stored missing-wall boundary.
// Generated explicit polygon; all coordinates are parameter expressions.
parameter ar = 1.5
parameter re = pi/(2*(ar-1)+pi)
parameter lf = (pi-pi*re)/2
parameter th = {angle}
parameter eps2 = 1e-24
parameter ell = 1
parameter ring_count = {count}
parameter apoly = 0
parameter ppoly = 0
parameter a_e = pi/(2*ellipticE(1-1/ar^2))
parameter b_e = a_e/ar
parameter guard_rr = 0.1
parameter guard_cy = -re+2*guard_rr
parameter guard_cz = 3
define vertex attribute cc_seed_flat integer
symmetric_content
integral_order 5
'''
    if ellipse:
        text += f'GAP_CONSTANT {1 if gap is None else gap}\n'
    text += f'''
constraint 1{' convex' if ellipse else ''}
formula: {level} = 0
energy:
e1: -cos(th*pi/180)*z*({ny})
e2: cos(th*pi/180)*z*({nx})
e3: 0
content:
c1: -z*(x*({nx})+y*({ny}))/3*({ny})
c2: z*(x*({nx})+y*({ny}))/3*({nx})
c3: 0

constraint 2 nonnegative
formula: {level} = 0

vertices
'''
    for ring in range(2):
        for j in range(count):
            if ellipse:
                xx, yy = f'a_e*cos(2*pi*{j}/ring_count)', f'b_e*sin(2*pi*{j}/ring_count)'
            else:
                quarter, k = divmod(j, count//4)
                if quarter == 0: xx,yy = f'lf-2*lf*{k}/(ring_count/4)', 're'
                elif quarter == 1: xx,yy = f'-lf+re*cos(pi/2+pi*{k}/(ring_count/4))', f're*sin(pi/2+pi*{k}/(ring_count/4))'
                elif quarter == 2: xx,yy = f'-lf+2*lf*{k}/(ring_count/4)', '-re'
                else: xx,yy = f'lf+re*cos(-pi/2+pi*{k}/(ring_count/4))', f're*sin(-pi/2+pi*{k}/(ring_count/4))'
            text += f'{ring*count+j+1} ({xx}) ({yy}) ({"-" if ring==0 else ""}ell/2) constraint 1\n'
    text += f'{2*count+1} 0 0 (-ell/2) constraint 2\n{2*count+2} 0 0 (ell/2) constraint 2\n'
    # A comment-switched free octahedral sphere seed, separated axially from
    # the plug. Remove only the // GUARD prefixes to exercise body 2.
    guard_points = [(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1),(0,0,-1)]
    guard_faces = [(4,0,2),(4,2,1),(4,1,3),(4,3,0),(5,2,0),(5,1,2),(5,3,1),(5,0,3)]
    guard_edges, guard_face_edges = [], []
    for face in guard_faces:
        oriented = []
        for ii in range(3):
            pair = (face[ii],face[(ii+1)%3])
            if pair in guard_edges: signed = guard_edges.index(pair)+1
            elif pair[::-1] in guard_edges: signed = -(guard_edges.index(pair[::-1])+1)
            else:
                guard_edges.append(pair)
                signed = len(guard_edges)
            oriented.append((1 if signed>0 else -1)*(4*count+abs(signed)))
        guard_face_edges.append(oriented)
    if kind == 'stadium':
        for ii,(xx,yy,zz) in enumerate(guard_points):
            text += f'// GUARD {2*count+3+ii} ({xx}*guard_rr) (guard_cy+{yy}*guard_rr) (guard_cz+{zz}*guard_rr) constraint 2\n'
    text += '\nedges\n'
    for ring in range(2):
        for j in range(count):
            current, following = ring*count+j+1, ring*count+(j+1)%count+1
            if ring: current,following = following,current
            text += f'{ring*count+j+1} {current} {following} constraint 1\n'
        for j in range(count):
            text += f'{2*count+ring*count+j+1} {2*count+ring+1} {ring*count+j+1}\n'
    if kind == 'stadium':
        for ii,(aa,bb) in enumerate(guard_edges):
            text += f'// GUARD {4*count+1+ii} {2*count+3+aa} {2*count+3+bb}\n'
    text += '\nfaces\n'
    for ring in range(2):
        for j in range(count):
            boundary = ring*count+j+1
            spoke = 2*count+ring*count+j+1
            following = 2*count+ring*count+(j+1)%count+1
            if ring: edges = f'{spoke} {-boundary} {-following}'
            else: edges = f'{following} {-boundary} {-spoke}'
            text += f'{ring*count+j+1} {edges}\n'
    if kind == 'stadium':
        for ii,face in enumerate(guard_face_edges):
            text += f'// GUARD {2*count+1+ii} ' + ' '.join(str(e) for e in face) + '\n'
    text += '\nbodies\n1 ' + ' '.join(str(j+1) for j in range(2*count)) + ' density 0\n'
    if kind == 'stadium':
        text += '// GUARD 2 ' + ' '.join(str(2*count+1+ii) for ii in range(8)) + ' volume (4*guard_rr^3/3) density 0\n'
    text += '\nread\n'
    text += '''apoly := sum(edge ee where on_constraint 1 and avg(ee.vertex,z)<0, (ee.vertex[1].x*ee.vertex[2].y-ee.vertex[2].x*ee.vertex[1].y))/2;
ppoly := sum(edge ee where on_constraint 1 and avg(ee.vertex,z)<0, ee.length);
body[1].target := apoly*ell;
recalc;
set vertex cc_seed_flat (abs(x)<lf-1e-10) where on_constraint 1;
printf "CC_LOAD %.17g %.17g %.17g %.17g\\n", total_energy,body[1].volume,2*apoly-cos(th*pi/180)*ppoly*ell,apoly*ell;
'''
    return text

if __name__ == '__main__':
    import argparse
    import os
    import subprocess
    parser = argparse.ArgumentParser(description='Generate a Task 2 channel spike seed, optionally run its CLI script.')
    parser.add_argument('--shape', choices=('stadium','ellipse','stadium-sector'), required=True)
    parser.add_argument('--count', type=int, default=96)
    parser.add_argument('--angle', type=float, default=60)
    parser.add_argument('--gap', type=float)
    parser.add_argument('--guard', action='store_true')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--commands', type=Path)
    parser.add_argument('--mode', default='full', help='Named @begin/@end block in the command file; default runs the main script.')
    parser.add_argument('--cli', type=Path, default=root/'build-native/bin/evolver.exe')
    args = parser.parse_args()
    if args.count < 8 or args.count % 4:
        parser.error('--count must be a multiple of 4, at least 8')
    if args.guard and args.shape != 'stadium':
        parser.error('--guard requires --shape stadium')
    text = datafile(args.shape, args.count, args.angle, args.gap)
    if args.guard:
        text = text.replace('// GUARD ', '')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(text, encoding='utf-8')
    if args.commands:
        commands = args.commands.read_text(encoding='utf-8')
        if args.mode != 'full':
            marker = '// @begin ' + args.mode + '\n'
            if marker not in commands:
                parser.error('command block not found: ' + args.mode)
            commands = commands.split(marker,1)[1].split('// @end',1)[0]
        env = dict(os.environ, EVOLVERPATH=str(root/'fe')+os.pathsep+str(root/'doc'))
        run = subprocess.run([str(args.cli.resolve()),'-x',str(args.output.resolve())],
            input=commands.encode('utf-8'), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            env=env, cwd=root, timeout=300,
            creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
        args.output.with_suffix('.stdout.txt').write_bytes(run.stdout)
        args.output.with_suffix('.stderr.txt').write_bytes(run.stderr)
        print('CLI exit',run.returncode)
        raise SystemExit(run.returncode)
