from pathlib import Path


def read_app_conf(path=None):
    if path is None:
        path = Path(__file__).resolve().parent.parent / 'app.conf'
    fields = {}
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        key, equals, value = line.split(';', 1)[0].partition('=')
        if equals:
            fields[key.strip()] = value.strip()
    return fields
