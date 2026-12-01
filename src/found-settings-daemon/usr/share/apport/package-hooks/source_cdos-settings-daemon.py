import re

import apport.packaging


def add_info(report):
    for path in report.get("Stacktrace", "").split():
        match = re.fullmatch(r"/usr/lib/cdos-settings-daemon-3\.0/lib([\w-]+)\.so", path)
        if not match:
            continue
        package = apport.packaging.get_file_package(path)
        if package and package not in {"found-settings-daemon", "cdos-settings-daemon"}:
            report.add_package_info(package)
            return
        component = match[1]
        title = report.get("Title") or report.standard_title()
        report["Title"] = f"[{component}]: {title}"
        report["Tags"] = f"{report.get('Tags', '')} {component}".strip()
        return
