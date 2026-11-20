"""Draw the elliptic minimum-energy maps (P5-3) from the frozen winners.csv.

One PNG per aspect ratio, figures/p5-3-ellipse-map-AR<ar>.png: contact angle
against V*, each 0.1 V* cell coloured by the winning family. Cells whose
runner-up is within TIE E* (the P5-3 tie threshold, review RV-14) are hatched.
AR 3.0 is not drawn: it is not a winner map (review RV-12).
matlab/ellipse_maps.m writes the numbers (P5-3.result.json); this script only
draws them.

Usage (from research/jaron-2008): python scripts/plot_ellipse_maps.py
"""
import csv
import json
from pathlib import Path

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Patch

PROJECT = Path(__file__).resolve().parents[1]
TIE = 0.02   # E*, as matlab/ellipse_maps.m
NAMES = {'25368f1a-38c6-4a93-a2ce-6b4bcb762ff5': 'end drop', '2d6260a0-91d8-4942-aa96-36e3407ad418': 'side drop',
         '8b590960-45e8-44d2-8b6f-048fe32753b0': 'plug', '1ac1c1ce-ae45-47ec-94f4-9c0cf003183d': 'connected sleeve',
         'split_sleeve': 'split sleeve'}
COLOURS = {'end drop': '#d95f02', 'side drop': '#7570b3', 'plug': '#1b9e77', 'connected sleeve': '#e6ab02',
           'split sleeve': '#666666'}


def main():
    path = PROJECT/'data/tables/ellipse-regime/winners.csv'
    with path.open(newline='', encoding='utf-8-sig') as stream:
        rows = list(csv.DictReader(stream))
    factors = json.loads((PROJECT/'data/inputs/P5-3.json').read_text(encoding='utf-8'))['estar_per_energy']
    for ar in sorted({r['geometry [1]'] for r in rows if r['geometry [1]'] != '3.0'}, key=float):
        fig, ax = plt.subplots(figsize=(9, 4.2))
        seen = set()
        has_tie = False
        for r in rows:
            if r['geometry [1]'] != ar:
                continue
            name = NAMES.get(r['family [1]'], r['family [1]'])
            seen.add(name)
            v, theta = float(r['v [volume]']), float(r['theta [deg]'])
            tied = int(r['candidates [1]']) > 1 and float(r['margin [energy]'])*factors[ar] < TIE
            has_tie |= tied
            ax.add_patch(plt.Rectangle((v - 0.05, theta - 4), 0.1, 8, facecolor=COLOURS[name],
                                       edgecolor='black', lw=0, hatch='///' if tied else None))
        ax.set_xlim(0, 6.1)
        ax.set_ylim(0, 90)
        ax.set_yticks([10, 20, 40, 60, 80])
        ax.set_xlabel('V*')
        ax.set_ylabel('contact angle (deg)')
        ax.set_title(f'Minimum-energy shape, elliptic tube AR {ar}')
        ax.grid(True, alpha=0.3)
        legend = [Patch(color=COLOURS[n], label=n) for n in COLOURS if n in seen]
        if has_tie:
            legend.append(Patch(facecolor='white', edgecolor='black', hatch='///', label='within 0.02 E*'))
        ax.legend(handles=legend, loc='center left', bbox_to_anchor=(1.01, 0.5))
        fig.tight_layout()
        out = PROJECT/f'figures/p5-3-ellipse-map-AR{ar}.png'
        fig.savefig(out, dpi=150)
        plt.close(fig)
        print(out.relative_to(PROJECT).as_posix())


if __name__ == '__main__':
    main()
