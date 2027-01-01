"""Host UI language. Never change the process locale or guest environment."""
import os
import re


def resolve(choice='auto', env=None):
    if choice in ('en', 'ja', 'zh'):
        return choice
    if choice != 'auto':
        raise ValueError('Expected auto, en, ja or zh')
    env = os.environ if env is None else env
    # LANGUAGE is an ordered list of preferred translations.
    for key in ('LANGUAGE', 'LC_ALL', 'LC_MESSAGES', 'LANG'):
        value = env.get(key, '')
        if not value:
            continue
        for entry in value.split(':'):
            code = re.split(r'[-_.@]', entry.strip().lower(), maxsplit=1)[0]
            if code in ('en', 'ja', 'zh'):
                return code
        return 'en'
    return 'en'


_language = resolve()


def select(choice):
    global _language
    _language = resolve(choice)


def add_option(parser):
    parser.add_argument('--lang', choices=('auto', 'en', 'ja', 'zh'), default='auto',
                        help='window language (default: system preference, English if unsupported)')


def ui(en, ja, zh):
    if _language == 'zh':
        return zh
    return ja if _language == 'ja' else en
