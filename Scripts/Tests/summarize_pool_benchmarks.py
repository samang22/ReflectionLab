"""Summarize independent UE pool benchmark runs using only the standard library."""
import argparse, csv, json, statistics
from pathlib import Path

def summarize(directory, three_way=False):
    groups = {}
    cold = {}
    gc = {}
    variants = {'before','after','none'} if three_way else {'before','after'}
    for path in sorted(directory.glob('*.csv')):
        if path.stem.split('_')[0] not in variants: continue
        for row in csv.DictReader(path.open(encoding='utf-8-sig')):
            phase = row['label'].split('_')[0]
            key = (row['scenario'], int(row['batch']))
            if row['phase'] == 'gc' and int(row['iteration']) >= 4:
                gc.setdefault(key, {}).setdefault(phase, {}).setdefault(row['label'], []).append(float(row['milliseconds']))
            if row['phase'] == 'cold':
                cold.setdefault(key, {}).setdefault(phase, []).append(float(row['milliseconds']))
            # Exclude creation and the first three reuse iterations, identically on both builds.
            if row['phase'] != 'warm' or int(row['iteration']) < 4: continue
            groups.setdefault(key, {}).setdefault(phase, {}).setdefault(row['label'], []).append(float(row['milliseconds']))
    results = []
    for (scenario, batch), phases in sorted(groups.items()):
        if set(phases) != variants: raise ValueError(f'Missing variants {variants-set(phases)}: {scenario}/{batch}')
        item = {'scenario':scenario, 'batch':batch}
        for phase, runs in phases.items():
            if len(runs) != 5: raise ValueError(f'Expected 5 independent runs: {phase} {scenario}/{batch}')
            medians = [statistics.median(v) for v in runs.values()]
            all_samples = sorted(v for values in runs.values() for v in values)
            item[phase] = {'median_ms':statistics.median(medians), 'run_median_min_ms':min(medians),
                'run_median_max_ms':max(medians), 'pooled_p95_ms':all_samples[int(.95*(len(all_samples)-1))],
                'samples':len(all_samples), 'run_medians_ms':medians}
        item['reduction_percent'] = (1 - item['after']['median_ms']/item['before']['median_ms'])*100
        item['delta_ms'] = item['after']['median_ms']-item['before']['median_ms']
        item['cold_before_median_ms'] = statistics.median(cold[(scenario,batch)]['before'])
        item['cold_after_median_ms'] = statistics.median(cold[(scenario,batch)]['after'])
        if three_way:
            item['cold_none_median_ms'] = statistics.median(cold[(scenario,batch)]['none'])
            item['none_to_before_ratio'] = item['none']['median_ms']/item['before']['median_ms']
            item['none_to_after_ratio'] = item['none']['median_ms']/item['after']['median_ms']
            gc_runs = gc[(scenario,batch)]['none']
            if len(gc_runs) != 5: raise ValueError(f'Missing GC samples: {scenario}/{batch}')
            gc_medians = [statistics.median(samples) for samples in gc_runs.values()]
            item['none_gc'] = {'median_ms':statistics.median(gc_medians),
                'run_median_min_ms':min(gc_medians), 'run_median_max_ms':max(gc_medians),
                'samples':sum(len(samples) for samples in gc_runs.values())}
        results.append(item)
    return results

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('directory',type=Path)
    parser.add_argument('--output',type=Path)
    parser.add_argument('--three-way', action='store_true')
    args = parser.parse_args()
    results = summarize(args.directory, args.three_way)
    if args.output: args.output.write_text(json.dumps(results,indent=2),encoding='utf-8')
    for row in results:
        suffix = f"; no-pool {row['none']['median_ms']:.4f} ms; GC {row['none_gc']['median_ms']:.4f} ms" if args.three_way else ''
        print(f"{row['scenario']:24} {row['batch']:4}  {row['before']['median_ms']:.4f} -> {row['after']['median_ms']:.4f} ms  {row['reduction_percent']:+.1f}%{suffix}")
