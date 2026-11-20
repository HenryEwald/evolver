"""Write the AR 3 production control or 40-degree anchor jobs and starting meshes."""
import argparse
import json

from plug_graph_release import plug_seed
from plug_rim_pilot import PROJECT, SOURCE, refine_source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--theta', type=int, choices=(40, 60), default=60)
    theta = parser.parse_args().theta
    volumes = (5.6875, 5.7875) if theta == 60 else (4.,)
    input_folder = PROJECT/'data/inputs'
    seed_folder = PROJECT/'runs/cc-plug-rerun-seeds'
    seed_folder.mkdir(parents=True, exist_ok=True)
    archived = json.loads((input_folder/'task49-s2b9-jobs.json').read_text(encoding='utf-8'))
    arguments = next(job['arguments'] for job in archived['jobs'] if job['id'] == 'p5-ar3.0-plug-th60-nf-s2b9')
    design = arguments['design']
    design['study']['iterations'] = 400
    design_path = input_folder/'plug-rerun-design.evfd'
    design_path.write_text(json.dumps(design, indent=2) + '\n', encoding='utf-8')
    options = {key: arguments[key] for key in ('family', 'geometry', 'normalized')}
    original = (SOURCE/'model.fe').read_text(encoding='utf-8')
    jobs = []
    for fine in (False, True):
        template = refine_source(original) if fine else original
        for volume in volumes:
            name = f'ar3-plug-{theta}-{volume:g}-' + ('fine' if fine else 'base')
            seed_file = seed_folder/f'{name}.fe'
            model, _, _ = plug_seed(theta, True, volume, template, plane_groups=16)
            seed_file.write_text(model, encoding='utf-8')
            jobs.append(dict(id=name, tool='existence_find', design_path=design_path.relative_to(PROJECT).as_posix(),
                             estimate_s=240 if fine else 90, replay='points',
                             arguments=dict(options, theta=theta, v0=[volume],
                                            v_min=round(volume-.01, 4), v_max=round(volume+.01, 4),
                                            step=.01, directions='seed_only',
                                            seed_datafile=seed_file.relative_to(PROJECT).as_posix())))
    filename = 'plug-rerun-jobs.json' if theta == 60 else 'plug-rerun-40-anchor-jobs.json'
    (input_folder/filename).write_text(json.dumps(dict(project=archived['project'], jobs=jobs),
                                                 indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
