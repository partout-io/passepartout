#!/usr/bin/env python3
"""Select app tests from PR paths and write GitHub Actions outputs."""
import json
import os
import subprocess


def main():
    with open(os.environ['GITHUB_EVENT_PATH']) as source:
        event = json.load(source)
    apps = ['apple', 'android', 'windows']
    selected = apps
    if 'pull_request' in event:
        pr = event['pull_request']
        changed = subprocess.check_output([
            'git', 'diff', '--name-only', '-z', '--no-renames',
            pr['base']['sha'] + '...' + pr['head']['sha'],
        ]).decode().split('\0')
        selected = {app for app in apps
                    if any(path.startswith('app-' + app + '/') for path in changed)}
        if any(path.startswith('cmake/') for path in changed):
            selected.add('windows')
    with open(os.environ['GITHUB_OUTPUT'], 'a') as output:
        for app in apps:
            print(app + '=' + str(app in selected).lower(), file=output)


if __name__ == '__main__':
    main()
