"""An exported game in the browser, for the gates: export it, open its page, fetch what it reports."""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_programs
from browser import visit

DAI = os.path.join(run_programs.ROOT, "build", "dai")


def export(project, folder):
    """Needs tools/build_runtime.sh and tools/web/build_player.sh."""
    subprocess.run([DAI, "export", "project=" + project, "out=" + folder, "target=web"], check=True)


def open_page(folder, parameters, seconds, here):
    """Opens <folder>/bundle/site with ?parameters; returns the folder with what the page sent."""
    bundle = os.path.join(folder, "bundle")
    run_programs.add_server(bundle)
    reports = os.path.join(bundle, "reports")
    shutil.rmtree(reports, ignore_errors=True)
    page = "index.html?" + "&".join("%s=%s" % item for item in parameters.items() if item[1])
    if here:
        visit(os.path.join(bundle, "site"), page, "done.txt", reports, seconds=seconds)
    else:
        run_programs.send_to_a_card(bundle, seconds, page)
    return reports
