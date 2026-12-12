"""Preview/start the queue on agy with a named model pin (user request 2026-12-12).

    python tools/agent_control/run_agy.py neon             # preview, no AI launched
    python tools/agent_control/run_agy.py sonnet --execute [--allow-dirty]
    python tools/agent_control/run_agy.py sonnet-medium --review-backend claude --review-model opus-medium

The variant names and exact model IDs come from agent_models.<backend>.variants in
agent/tools.windows.json. The agy pin is the worker's, and also the reviewer's unless
--review-backend or --review-model chooses another.
Other arguments go to continuous.py and override the lead's usual run settings below.
"""
import argparse
import json
import sys
import continuous
import supervise

DEFAULTS = ['--minutes', '60', '--verification-minutes', '60', '--review-minutes', '20',
            '--max-attempts', '3', '--max-cycles', '30']


def run_args(variant, rest):
    registry = json.loads((supervise.ROOT / 'agent/tools.windows.json').read_text())
    variants = registry['agent_models']['agy'].get('variants', {})
    if variant not in variants:
        raise SystemExit(f'Unknown agy model variant {variant!r}; pinned: {", ".join(sorted(variants))}')
    given = {arg for arg in rest if arg.startswith('--')}
    defaults = [arg for i, arg in enumerate(DEFAULTS)
                if (DEFAULTS[i - (i % 2)] not in given)]
    return ['--backend', 'agy', '--worker-model', variant, *defaults, *rest]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('variant', help='agy model variant, for example neon or sonnet')
    args, rest = parser.parse_known_args(argv)
    return continuous.main(run_args(args.variant, rest))


if __name__ == '__main__':
    sys.exit(main())
