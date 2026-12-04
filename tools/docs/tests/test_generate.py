import html
import os
import re
import shutil

import pytest

from generate import generate, ini_line, read_headers
from klee import pin_type, serialize_function
from reflect import Property, Specifiers, parse_header
from test_reflect import SUBSYSTEM

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
PUBLIC = os.path.join(REPO, "Plugins", "SteamInputSimplePlugin", "Source", "SteamInputSimplePlugin", "Public")
MODULE = "SteamInputSimplePlugin"


def test_pin_types():
    assert pin_type("bool", MODULE).category == "bool"
    assert pin_type("const FText&", MODULE).category == "text"
    assert pin_type("ESteamDualSenseTrigger", MODULE).sub_object == f"/Script/CoreUObject.Enum'/Script/{MODULE}.ESteamDualSenseTrigger'"
    assert pin_type("FLinearColor", MODULE).sub_object == "/Script/CoreUObject.ScriptStruct'/Script/CoreUObject.LinearColor'"
    array = pin_type("TArray<FSteamControllerInfo>", MODULE)
    assert (array.category, array.container) == ("struct", "Array")
    assert pin_type("APlayerController*", MODULE).sub_object == "/Script/CoreUObject.Class'/Script/Engine.PlayerController'"


def test_member_function_node_has_target_and_exec_pins():
    (cls,) = parse_header(SUBSYSTEM).classes
    node = serialize_function(cls, cls.functions[0], MODULE)
    assert node.startswith("Begin Object Class=/Script/BlueprintGraph.K2Node_CallFunction")
    assert f"MemberParent=\"/Script/CoreUObject.Class'/Script/{MODULE}.SteamInputSubsystem'\"" in node
    assert 'PinName="execute"' in node and 'PinName="then"' in node
    assert re.search(r'PinName="self".*bHidden=False', node)
    assert node.rstrip().endswith("End Object")


def test_pure_node_and_defaults():
    (cls,) = parse_header(SUBSYSTEM).classes
    pure = serialize_function(cls, cls.functions[1], MODULE)
    assert "bIsPureFunc=True" in pure and 'PinName="execute"' not in pure
    vibration = serialize_function(cls, cls.functions[2], MODULE)
    assert 'DefaultValue="0.0"' in vibration
    assert serialize_function(cls, cls.functions[2], MODULE) == vibration  # stable ids: same input, same page


def test_ini_lines():
    def prop(ptype, default=None):
        return Property("Name", ptype, default, None, Specifiers())
    assert ini_line(prop("bool", "true")) == "Name=True"
    assert ini_line(prop("FString", 'TEXT("Glyph")')) == "Name=Glyph"
    assert ini_line(prop("ESwitchLayout", "ESwitchLayout::Auto")) == "Name=Auto"
    assert ini_line(prop("TArray<FThing>")) == "+Name=(...)"


def test_plugin_headers_generate_complete_pages(tmp_path):
    """Smoke test over the real headers: strict passes and every Blueprint function lands on a page."""
    site = tmp_path / "site"
    (site / "docs").mkdir(parents=True)
    shutil.copy(os.path.join(REPO, "docs_src", "mkdocs.base.yml"), site / "mkdocs.base.yml")
    assert generate(PUBLIC, str(site), MODULE, {"SteamInputSimplePlugin.h"}, strict=True) == 0

    pages = {p.name: html.unescape(p.read_text()) for p in (site / "docs" / "api").iterdir()}
    expected = 0
    for header in read_headers(PUBLIC, {"SteamInputSimplePlugin.h"}):
        page = pages[os.path.basename(header.path)[:-2] + ".md"]
        for cls in header.classes:
            for fn in cls.functions:
                if fn.is_blueprint:
                    expected += 1
                    assert f'MemberName="{fn.name}"' in page, fn.name
    assert expected >= 40

    raw_count = 0
    for name in os.listdir(PUBLIC):
        with open(os.path.join(PUBLIC, name)) as f:
            raw_count += len(re.findall(r"UFUNCTION\(\s*Blueprint(Callable|Pure)", f.read()))
    assert expected == raw_count

    config = (site / "mkdocs.yml").read_text()
    assert "api/SteamInputSubsystem.md" in config
    assert "!!python/name:pymdownx.superfences.fence_code_format" in config


@pytest.mark.parametrize("missing", ["/** The subsystem. */\n"])
def test_strict_fails_on_undocumented_class(tmp_path, missing):
    headers = tmp_path / "Public"
    headers.mkdir()
    (headers / "Sub.h").write_text(SUBSYSTEM.replace(missing, ""))
    site = tmp_path / "site"
    (site / "docs").mkdir(parents=True)
    (site / "mkdocs.base.yml").write_text("nav:\n  - API reference: api/index.md\n")
    assert generate(str(headers), str(site), MODULE, set(), strict=True) == 1
    assert generate(str(headers), str(site), MODULE, set(), strict=False) == 0
