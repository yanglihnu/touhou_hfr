"""Prepare the TH20 Simplified Chinese data from the standalone 2025-09-06 ZIP."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import tempfile
import zipfile


ARCHIVE_SHA256 = 'b58eeee1cf2162dbdad6181286e0ec669a97c4bf5dca38e677535ad3d837fdd5'
GAME_SHA256 = 'b0b5847b5f6dc43d51535ed9903a85485547b27dc053587544aac0f148ea4eaf'
INSTALL_DIR = 'th20_hfr_zh-hans'
BASE = 'repos/nmlgc/base_tsa'
SCRIPT = 'repos/script_zh-hans/tsa'
LANG = 'repos/thpatch/lang_zh-hans'
RUNTIME_DLLS = (
    'bmpfont_create_gdi.dll', 'bmpfont_create_gdiplus.dll', 'jansson.dll',
    'libpng16.dll', 'thcrap.dll', 'thcrap_tsa.dll', 'win32_utf8.dll', 'zlib-ng.dll',
)
VERSION_TEXT_PATCHES = (
    'sprintf_rep', 'sprintf_call_ebp-510', 'sprintf_call_ebp-110', 'ascii_sprintf',
    'trophy_ingame_lineflip_1', 'trophy_ingame_lineflip_2',
    'std_string_array_to_string_literal_array', 'std_string_c_str_to_deref', 'textbox_size',
    'ruby_prepare_1', 'ruby_prepare_2', 'center_align', 'spell_align', 'spell_result_align_1',
    'spell_result_align_2', 'spell_result_align_3', 'spell_result_align_4', 'spell_result_align_5',
    'musicroom_spoiler_center',
)
GLOBAL_TEXT_PATCHES = (
    'menu_desc_align', 'result_spell_align', 'spell_name_fetch', 'sprintf_call_ebp-50',
    'sprintf_call_ebp-88', 'sprintf_call_ebp-8c', 'sprintf_call_ebp-110', 'sprintf_call_ebp-208',
    'sprintf_call_ebp-200', 'sprintf_call_ebp-510', 'sprintf_msvcrt14_ebp-10c',
    'sprintf_replay_use_ecx_2', 'sprintf_replay_use_ecx_5', 'sprintf_rep', 'meiryo_strcmp_remove',
    'ending_copy_rem', 'ending_copy_rep', 'spell_align',
)


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def read_json(archive, path):
    source = archive.read(f'thcrap/{path}').decode('utf-8-sig')
    quoted = r'"(?:\\.|[^"\\])*"'
    source = re.sub(quoted + r'|//[^\r\n]*|/\*[\s\S]*?\*/',
                    lambda match: ' ' if match[0].startswith('/') else match[0], source)
    source = re.sub(quoted + r'|,(?=\s*[}\]])',
                    lambda match: '' if match[0] == ',' else match[0], source)
    return json.loads(source)


def pick(values, names):
    return {name: values[name] for name in names}


def write_stack(archive, destination):
    def write(path, content):
        target = destination / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(content)

    def write_json(path, content):
        write(path, (json.dumps(content, ensure_ascii=False, indent=2) + '\n').encode('utf-8'))

    def copy(path):
        write(path, archive.read(f'thcrap/{path}'))

    for dll in RUNTIME_DLLS:
        copy(f'bin/{dll}')

    for patch in (BASE, SCRIPT, LANG):
        name = f'{patch}/patch.js'
        write_json(name, pick(read_json(archive, name), ('id', 'title')))
    for name in ('formats.js', 'stringdefs.js'):
        copy(f'{BASE}/{name}')
    for name in ('stringdefs.js', 'themes.js'):
        copy(f'{LANG}/{name}')
    copy(f'{SCRIPT}/Touhou_Simhei.ttf')

    for name in archive.namelist():
        path = PurePosixPath(name)
        if path.parts[:5] in (('thcrap', 'repos', 'nmlgc', 'base_tsa', 'th20'),
                              ('thcrap', 'repos', 'thpatch', 'lang_zh-hans', 'th20')):
            if '..' in path.parts or path.suffix not in ('.js', '.jdiff', '.png'):
                continue
            copy(path.relative_to('thcrap').as_posix())

    versions = read_json(archive, f'{BASE}/versions.js')
    write_json(f'{BASE}/versions.js', {'hashes': pick(versions['hashes'], (GAME_SHA256,)), 'sizes': {}})

    global_data = read_json(archive, f'{BASE}/global.js')
    local_global = pick(global_data, ('thcrap_version_min', 'options', 'breakpoints', 'tlnotes'))
    local_global['binhacks'] = pick(global_data['binhacks'], GLOBAL_TEXT_PATCHES)
    write_json(f'{BASE}/global.js', local_global)

    game = read_json(archive, f'{BASE}/th20.js')
    write_json(f'{BASE}/th20.js', {'title': game['title'], 'latest': ['v1.00a'], 'breakpoints': game['breakpoints']})

    build_name = 'th20.v1.00a.js'
    build = read_json(archive, f'{BASE}/{build_name}')
    local_build = pick(build, ('breakpoints', 'codecaves', 'tsa_font_block', 'file_load_func', 'free_func'))
    local_build['binhacks'] = pick(build['binhacks'], VERSION_TEXT_PATCHES)
    # The bundled DLL exports this function. Its expression parser does not accept
    # the archive's symbol check in this field.
    local_build['binhacks']['ascii_sprintf'].pop('enable')
    write_json(f'{BASE}/{build_name}', local_build)

    for name, keys in (('global.js', ('font', 'binhacks', 'thcrap_version_min')), (build_name, ('binhacks',))):
        write_json(f'{SCRIPT}/{name}', pick(read_json(archive, f'{SCRIPT}/{name}'), keys))

    write_json('config/zh-hans.js', {
        'console': False,
        'dat_dump': False,
        'patched_files_dump': False,
        'patches': [{'archive': f'{patch}/'} for patch in (BASE, SCRIPT, LANG)],
    })


def prepare(archive, game):
    if sha256(archive) != ARCHIVE_SHA256:
        raise ValueError('Expected the 2025-09-06 standalone TH20 Simplified Chinese ZIP.')
    if sha256(game / 'th20.exe') != GAME_SHA256:
        raise ValueError('Expected the supported original Steam th20.exe.')

    installed = game / INSTALL_DIR
    with tempfile.TemporaryDirectory(prefix='.th20-hfr-', dir=game) as temporary:
        staged = Path(temporary) / INSTALL_DIR
        with zipfile.ZipFile(archive) as patch:
            write_stack(patch, staged)
        if installed.exists():
            files = ('bin', 'config', 'repos')
            generated = {p.relative_to(staged): sha256(p) for p in staged.rglob('*') if p.is_file()}
            current = {p.relative_to(installed): sha256(p) for folder in files
                       for p in (installed / folder).rglob('*') if p.is_file()}
            if current != generated:
                raise FileExistsError(f'Existing localization files differ from this package: {installed}')
        else:
            staged.rename(installed)
    return installed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path, help='The original 2025-09-06 localization ZIP')
    parser.add_argument('game_directory', type=Path, help='The Steam TH20 game directory')
    args = parser.parse_args()
    try:
        print(prepare(args.archive, args.game_directory.resolve(strict=True)))
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
