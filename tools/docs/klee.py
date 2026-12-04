"""
Blueprint node pictures: serializes a UFUNCTION as the text Unreal copies to the clipboard (a K2Node_CallFunction),
which klee.js draws on a canvas. Based on UnrealFP's export_to_unreal.py, extended for member functions (a Target
pin of the owning class), enums, structs, text/name pins, defaults, world context and DefaultToSelf.
"""

from __future__ import annotations

import hashlib
import re

from reflect import Class, Function, Param, display_name

# C++ type -> (PinCategory, PinSubCategory). Anything else: enum/struct/object by its prefix.
_SIMPLE = {
    "bool": ("bool", ""),
    "int32": ("int", ""),
    "int": ("int", ""),
    "uint8": ("byte", ""),
    "int64": ("int64", ""),
    "float": ("float", ""),
    "double": ("float", ""),
    "FString": ("string", ""),
    "FText": ("text", ""),
    "FName": ("name", ""),
}

_ENGINE_STRUCTS = {
    "FLinearColor": "/Script/CoreUObject.LinearColor",
    "FVector": "/Script/CoreUObject.Vector",
    "FVector2D": "/Script/CoreUObject.Vector2D",
    "FRotator": "/Script/CoreUObject.Rotator",
    "FTransform": "/Script/CoreUObject.Transform",
    "FKey": "/Script/InputCore.Key",
}

_ENGINE_CLASSES = {
    "UObject": "/Script/CoreUObject.Object",
    "APlayerController": "/Script/Engine.PlayerController",
    "UTexture2D": "/Script/Engine.Texture2D",
    "ULocalPlayer": "/Script/Engine.LocalPlayer",
}


class PinType:
    def __init__(self, category: str, sub_object: str = "", container: str = "None", is_ref: bool = False, is_const: bool = False):
        self.category = category
        self.sub_object = sub_object
        self.container = container
        self.is_ref = is_ref
        self.is_const = is_const

    def serialize(self) -> str:
        sub = f"\"{self.sub_object}\"" if self.sub_object else "None"
        return (
            f'PinType.PinCategory="{self.category}",PinType.PinSubCategory="",PinType.PinSubCategoryObject={sub},'
            f"PinType.PinSubCategoryMemberReference=(),PinType.PinValueType=(),PinType.ContainerType={self.container},"
            f"PinType.bIsReference={self.is_ref},PinType.bIsConst={self.is_const},PinType.bIsWeakPointer=False,"
            f"PinType.bIsUObjectWrapper=False,PinType.bSerializeAsSinglePrecisionFloat=False"
        )


def pin_type(cpp_type: str, module: str) -> PinType:
    t = cpp_type.strip()
    is_const = t.startswith("const ")
    t = re.sub(r"^const\s+", "", t)
    is_ref = t.endswith("&")
    t = t.rstrip("&*").strip()
    container = "None"
    m = re.match(r"(TArray|TSet|TMap)<(.*)>$", t)
    if m:
        container = {"TArray": "Array", "TSet": "Set", "TMap": "Map"}[m.group(1)]
        t = m.group(2).split(",")[0].strip().rstrip("*")
    m = re.match(r"(?:TObjectPtr|TSoftObjectPtr|TWeakObjectPtr)<(.*)>$", t)
    if m:
        t = m.group(1).strip()
    if t in _SIMPLE:
        category, _ = _SIMPLE[t]
        return PinType(category, "", container, is_ref, is_const)
    if t in _ENGINE_STRUCTS:
        return PinType("struct", f"/Script/CoreUObject.ScriptStruct'{_ENGINE_STRUCTS[t]}'", container, is_ref, is_const)
    if t.startswith("E"):
        return PinType("byte", f"/Script/CoreUObject.Enum'/Script/{module}.{t}'", container, is_ref, is_const)
    if t.startswith("F"):
        return PinType("struct", f"/Script/CoreUObject.ScriptStruct'/Script/{module}.{t}'", container, is_ref, is_const)
    if t in _ENGINE_CLASSES:
        return PinType("object", f"/Script/CoreUObject.Class'{_ENGINE_CLASSES[t]}'", container, is_ref, is_const)
    if t[:1] in "UA":
        return PinType("object", f"/Script/CoreUObject.Class'/Script/{module}.{t[1:]}'", container, is_ref, is_const)
    return PinType("wildcard", "", container, is_ref, is_const)


def _guid(*parts: str) -> str:
    """Stable ids, so regenerating unchanged headers gives the same pages."""
    return hashlib.md5("/".join(parts).encode()).hexdigest().upper()


def _pin(node: str, name: str, ptype: PinType, *, output: bool = False, friendly: str = "", tooltip: str = "",
         default: str | None = None, hidden: bool = False) -> str:
    fields = [f"PinId={_guid(node, name, 'out' if output else 'in')}", f'PinName="{name}"']
    if friendly:
        fields.append(f'PinFriendlyName=NSLOCTEXT("K2Node", "{name}", "{friendly}")')
    if tooltip:
        fields.append(f'PinToolTip="{_escape(tooltip)}"')
    if output:
        fields.append('Direction="EGPD_Output"')
    fields.append(ptype.serialize())
    if default is not None:
        fields.append(f'DefaultValue="{_escape(default)}"')
    fields.append(
        "PersistentGuid=00000000000000000000000000000000,"
        f"bHidden={hidden},bNotConnectable=False,bDefaultValueIsReadOnly=False,bDefaultValueIsIgnored=False,"
        "bAdvancedView=False,bOrphanedPin=False,"
    )
    return "   CustomProperties Pin (" + ",".join(fields) + ")"


def _escape(text: str) -> str:
    return text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def _default_value(param: Param) -> str | None:
    if param.default is None:
        return None
    value = param.default.strip()
    if value in ("nullptr", "NULL"):
        return None
    if value in ("true", "false"):
        return value
    m = re.match(r"^(-?\d+(?:\.\d*)?)f?$", value)
    if m:
        number = m.group(1)
        return number + ("0" if number.endswith(".") else "")
    return value.split("::")[-1]


def serialize_function(owner: Class, fn: Function, module: str) -> str:
    """The clipboard text of a call node for fn."""
    node = f"{owner.name}.{fn.name}"
    meta = fn.specifiers.meta if fn.specifiers else {}
    pins: list[str] = []
    if not fn.is_pure:
        exec_type = PinType("exec")
        pins.append(_pin(node, "execute", exec_type))
        pins.append(_pin(node, "then", exec_type, output=True))
    self_class = f"/Script/CoreUObject.Class'/Script/{module}.{owner.script_name}'"
    pins.append(_pin(node, "self", PinType("object", self_class), friendly="Target", hidden=fn.is_static,
                     tooltip=f"Target\n{display_name(owner.script_name)} Object Reference"))
    for param in fn.params:
        if not param.name:
            continue
        ptype = pin_type(param.type, module)
        tooltip = (fn.doc.params.get(param.name) if fn.doc else "") or ""
        pins.append(_pin(
            node, param.name, ptype, output=param.is_output,
            friendly=display_name(param.name, is_bool=ptype.category == "bool"),
            tooltip=tooltip,
            default=None if param.is_output else _default_value(param),
            hidden=param.name == meta.get("WorldContext"),
        ))
    if fn.return_type != "void":
        pins.append(_pin(node, "ReturnValue", pin_type(fn.return_type, module), output=True, friendly="Return Value"))
    pure = "   bIsPureFunc=True\n" if fn.is_pure else ""
    const = "   bIsConstFunc=True\n" if fn.is_const and not fn.is_static else ""
    return (
        f'Begin Object Class=/Script/BlueprintGraph.K2Node_CallFunction Name="K2Node_CallFunction_0"\n'
        f"{pure}{const}"
        f'   FunctionReference=(MemberParent="{self_class}",MemberName="{fn.name}")\n'
        f"   NodePosX=0\n   NodePosY=0\n   NodeGuid={_guid(node)}\n"
        + "\n".join(pins)
        + "\nEnd Object\n"
    )
