#!/usr/bin/env python3
"""Firmware binding profiles shared by the resident and installer tooling.

Each profile maps the OS/board routines and data cells EVOKER needs.  The
resident selects the matching profile from the readable OS image header at
runtime; unknown builds fail closed instead of using guessed addresses.
"""

FIELDS = [
    "os_sig0", "os_sig1", "os_id_word",
    "alloc", "resolve", "free", "mode_transition",
    "archive_lookup", "archive_describe", "archive_retire",
    "archive_create", "archive_write",
    "var_lookup", "var_status", "var_value", "var_delete",
    "ps_get", "ps_set", "ps_remove",
    "board_cell", "locale_ptr_cell", "locale_selector", "locale_english",
    "row_source_cell", "stock_row_table", "row_rebuild_flag",
    "app_dir", "python_metadata", "stock_board_table",
    "spinner_byte", "second_modifier_byte",
    "home_title_id", "stock_row_count", "mode_quick_access_id",
    "module_class", "descriptor_id", "locale_bank_bytes",
]
FIELD_INDEX = {name: i for i, name in enumerate(FIELDS)}
WORDS = len(FIELDS)

MODULE_TYPE_BY_OS = {
    "7.0.0.3996": 15,
    "7.1.0.4421": 18,
    "7.1.0.4404": 18,
}
SUPPORTED_OS_VERSIONS = tuple(MODULE_TYPE_BY_OS)

def module_type_for_os(os_version):
    try:
        return MODULE_TYPE_BY_OS[os_version]
    except KeyError as exc:
        raise ValueError(f"unsupported OS version: {os_version}") from exc

def _p(alloc_type=3, guard=False, **kwargs):
    values = {
        "board_cell": 0x2009B100,
    }
    values.update(kwargs)
    missing = [name for name in FIELDS if name not in values]
    if missing:
        raise ValueError("missing profile fields: " + ", ".join(missing))
    extra = set(values) - set(FIELDS)
    if extra:
        raise ValueError("unknown profile fields: " + ", ".join(sorted(extra)))
    values["alloc_type"] = alloc_type
    values["alloc_guard"] = 1 if guard else 0
    return values

COMMON_71 = dict(
    alloc_type=3, home_title_id=0x0569, stock_row_count=16,
    locale_bank_bytes=0x3868,
    mode_quick_access_id=0xEC07, module_class=0x12, descriptor_id=0xB7,
    board_cell=0x2009B100, locale_ptr_cell=0x200A7F98,
    row_source_cell=0x200A73CC, row_rebuild_flag=0x200A74F2,
    app_dir=0x200A75C0, python_metadata=0x2009C704,
    spinner_byte=0x200DF856, second_modifier_byte=0x200CA7D5,
)

PROFILES = {
    "7.0.0.3996": _p(
        guard=True, os_sig0=0x7, os_sig1=0xF9C, os_id_word=0xE03F6000,
        alloc=0x4462D1, resolve=0x4438E9, free=0x443BA5,
        mode_transition=0x4390C9,
        archive_lookup=0x15A185, archive_describe=0x103D31,
        archive_retire=0x103F8D, archive_create=0x1039A5,
        archive_write=0x104051,
        var_lookup=0x44BD3D, var_status=0x441E3D,
        var_value=0x43FA09, var_delete=0x3BF46D,
        ps_get=0x1614F5, ps_set=0x1615B9, ps_remove=0x161565,
        locale_ptr_cell=0x200A4B78,
        locale_selector=0x509610, locale_english=0x4FF4E4,
        row_source_cell=0x200A3FD4, stock_row_table=0x534B44,
        row_rebuild_flag=0x200A40CA, app_dir=0x200A4194,
        python_metadata=0x2009C5FC, stock_board_table=0x1785BC,
        spinner_byte=0x200DC1DA, second_modifier_byte=0x200C72F9,
        home_title_id=0x055D, stock_row_count=14,
        locale_bank_bytes=0x35B0,
        mode_quick_access_id=0xEC08, module_class=0x11,
        descriptor_id=0xB7,
    ),
    "7.1.0.4421": _p(
        guard=True,
        os_sig0=0x107, os_sig1=0x1145, os_id_word=0x0057B142,
        alloc=0x451021, resolve=0x44E1C9, free=0x44EC6D,
        mode_transition=0x443F09,
        archive_lookup=0x15B42D, archive_describe=0x103D3D,
        archive_retire=0x103F99, archive_create=0x1039B1,
        archive_write=0x10405D,
        var_lookup=0x4578E1, var_status=0x44C6E1,
        var_value=0x44A041, var_delete=0x3C1539,
        ps_get=0x1628ED, ps_set=0x1629B1, ps_remove=0x16295D,
        locale_selector=0x520F10, locale_english=0x5165BC,
        stock_row_table=0x550964, stock_board_table=0x182024,
        **COMMON_71,
    ),
    # French 7.1 build: USB still reports pkg-version 7.1.0.4421, so the
    # resident selects this profile by its distinct OS signature word.
    "7.1.0.4421-fr": _p(
        guard=True,
        os_sig0=0x107, os_sig1=0x1145, os_id_word=0x0056F989,
        alloc=0x451CB9, resolve=0x44EE61, free=0x44F8F9,
        mode_transition=0x444BD9,
        archive_lookup=0x15B42D, archive_describe=0x103D3D,
        archive_retire=0x103F99, archive_create=0x1039B1,
        archive_write=0x10405D,
        var_lookup=0x458571, var_status=0x44D379,
        var_value=0x44ACD5, var_delete=0x3C1001,
        ps_get=0x1628ED, ps_set=0x1629B1, ps_remove=0x16295D,
        locale_selector=0x5231DC, locale_english=0x518888,
        stock_row_table=0x552C34, stock_board_table=0x182024,
        **COMMON_71,
    ),
    "7.1.0.4404": _p(
        guard=True,
        os_sig0=0x107, os_sig1=0x1134, os_id_word=0x0057AD82,
        alloc=0x451011, resolve=0x44E1B9, free=0x44EC5D,
        mode_transition=0x443EF9,
        archive_lookup=0x15B405, archive_describe=0x103D3D,
        archive_retire=0x103F99, archive_create=0x1039B1,
        archive_write=0x10405D,
        var_lookup=0x4578D1, var_status=0x44C6D1,
        var_value=0x44A031, var_delete=0x3C1529,
        ps_get=0x162811, ps_set=0x1628D5, ps_remove=0x162881,
        locale_selector=0x520ED0, locale_english=0x51657C,
        stock_row_table=0x550924, stock_board_table=0x181F48,
        **COMMON_71,
    ),
}

def ordered_profiles():
    return [PROFILES[key] for key in sorted(PROFILES)]

def profile_words(profile):
    return [int(profile[name]) for name in FIELDS]

def profile_blob():
    out = [len(PROFILES)]
    for p in ordered_profiles():
        out.extend(profile_words(p))
    return out

def profile_bytes():
    import struct
    return b"".join(struct.pack("<I", w & 0xFFFFFFFF) for w in profile_blob())
