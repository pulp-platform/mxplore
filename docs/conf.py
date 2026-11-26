# Copyright 2026 ETH Zurich and University of Bologna
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0

import os
import re
import shutil
import subprocess

here = os.path.dirname(os.path.abspath(__file__))

with open(os.path.join(here, '..', 'CMakeLists.txt')) as f:
    version = re.search(r'project\(mxplore VERSION (\S+)', f.read()).group(1)

project = 'MXplore'
copyright = '2026, ETH Zurich and University of Bologna'
author = 'ETH Zurich and University of Bologna'
release = version

# -- General configuration ---------------------------------------------------

extensions = ['myst_parser', 'sphinx_favicon']
templates_path = ['_templates']
exclude_patterns = ['_build', 'Thumbs.db', '.DS_Store']
suppress_warnings = []

myst_enable_extensions = ['dollarmath', 'linkify', 'replacements']
myst_heading_anchors = 3

# -- API reference: doxygen XML read by Breathe -------------------------------

doxygen = shutil.which(os.environ.get('DOXYGEN', 'doxygen'))
if doxygen:
    os.makedirs(os.path.join(here, '_build', 'doxygen'), exist_ok = True)
    subprocess.run([doxygen, 'Doxyfile'], cwd = here, check = True)
    extensions.append('breathe')
    breathe_projects = {'mxplore': os.path.join(here, '_build', 'doxygen', 'xml')}
    breathe_default_project = 'mxplore'
    breathe_domain_by_extension = {'h': 'c'}
elif os.environ.get('GITHUB_ACTIONS'):
    raise RuntimeError('doxygen is required to build the API reference')
else:
    print('doxygen not found: building without the API reference')
    exclude_patterns.append('api.md')
    suppress_warnings.append('toc.not_readable')

# -- Options for HTML output -------------------------------------------------

html_theme = 'sphinx_rtd_theme'
html_theme_options = {
    'style_nav_header_background': 'white',
    'logo_only': True,
}
html_static_path = ['_static']
html_logo = '_static/mxplore-logo.png'
favicons = [
    {
        'href': 'mxplore-icon-32.png'
    },
    {
        'href': 'mxplore-icon-64.png'
    },
    {
        'rel': 'apple-touch-icon',
        'href': 'mxplore-icon-180.png'
    },
]

# -- Version selector -------------------------------------------------------

current_version = os.environ.get('MXPLORE_DOCS_VERSION')
if not current_version:
    try:
        current_version = subprocess.check_output(['git', 'symbolic-ref', '--short', 'HEAD'],
                                                  stderr = subprocess.DEVNULL).decode().strip()
    except (subprocess.CalledProcessError, FileNotFoundError):
        pass
if not current_version:
    try:
        current_version = subprocess.check_output(['git', 'describe', '--tags', '--exact-match'],
                                                  stderr = subprocess.DEVNULL).decode().strip()
    except (subprocess.CalledProcessError, FileNotFoundError):
        pass

docs_url = os.environ.get('MXPLORE_DOCS_URL', 'https://pulp-platform.github.io/mxplore').rstrip('/')
versions = os.environ.get('MXPLORE_DOCS_VERSIONS', f'main devel v{version}').split()
branch_urls = {'main': docs_url, 'devel': docs_url + '/branch/devel'}
html_context = {
    'current_version': current_version or 'unknown',
    'versions': [[ref, branch_urls.get(ref, f'{docs_url}/tag/{ref}')] for ref in versions],
}
