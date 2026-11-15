# Stock live tool dispositions

Generated from exact live catalogs and call receipts. `V` is reviewed bounded
semantic evidence, `P` is save/release/reopen evidence; neither means general
correctness. A failed request remains in the error column after later success.
Advertised/discoverable counts: headless 207; GUI 222. Every row is advertised
and discoverable after load_tool_group(all). Invocability of uncalled tools
is unknown. GUI TraceRMI semantics are delegated, not executed here.

| Scope | Tool | Invoked | V | P | Errors retained | Disposition / raw calls |
|---|---|---|---|---|---|---|
| headless | `add_function_tag` | False | False | False | 0 | untested; no invocation |
| headless | `add_memory_reference` | True | True | False | 0 | verified-bounded; phase5/calls.json#2 |
| headless | `add_struct_field` | False | False | False | 0 | untested; no invocation |
| headless | `analysis_status` | True | True | False | 0 | verified-bounded; ./calls.json#34, phase2/calls.json#34, phase5/calls.json#7 |
| headless | `analyze_api_call_chains` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_call_graph` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_control_flow` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_data_region` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_dataflow` | True | True | False | 0 | verified-bounded; phase3/calls.json#7 |
| headless | `analyze_for_documentation` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_function_complete` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_function_completeness` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_global_completeness` | False | False | False | 0 | untested; no invocation |
| headless | `analyze_struct_field_usage` | False | False | False | 0 | untested; no invocation |
| headless | `apply_data_classification` | False | False | False | 0 | untested; no invocation |
| headless | `apply_data_type` | True | True | True | 0 | verified-bounded; phase3/calls.json#3 |
| headless | `apply_documentation` | False | False | False | 0 | untested; no invocation |
| headless | `archive_ingest_function` | False | False | False | 0 | untested; no invocation |
| headless | `archive_ingest_program` | False | False | False | 0 | untested; no invocation |
| headless | `archive_project` | False | False | False | 0 | untested; no invocation |
| headless | `audit_global` | False | False | False | 0 | untested; no invocation |
| headless | `audit_globals_in_function` | False | False | False | 0 | untested; no invocation |
| headless | `batch_rename_function_components` | False | False | False | 0 | untested; no invocation |
| headless | `batch_set_comments` | True | True | True | 1 | verified-bounded; phase3/calls.json#6 ERROR, phase4/calls.json#6 |
| headless | `batch_string_anchor_report` | False | False | False | 0 | untested; no invocation |
| headless | `bulk_fuzzy_match` | False | False | False | 0 | untested; no invocation |
| headless | `can_rename_at_address` | False | False | False | 0 | untested; no invocation |
| headless | `check_connection` | False | False | False | 0 | untested; no invocation |
| headless | `check_tools` | False | False | False | 0 | untested; no invocation |
| headless | `checkin_program` | False | False | False | 0 | untested; no invocation |
| headless | `clear_flow_and_repair` | False | False | False | 0 | untested; no invocation |
| headless | `clear_function_comments` | False | False | False | 0 | untested; no invocation |
| headless | `clear_instruction_flow_override` | False | False | False | 0 | untested; no invocation |
| headless | `clone_data_type` | False | False | False | 0 | untested; no invocation |
| headless | `close_program` | True | True | False | 0 | verified-bounded; ./calls.json#38, phase2/calls.json#38, phase3/calls.json#10, phase4/calls.json#9, phase6/calls.json#4 |
| headless | `close_project` | False | False | False | 0 | untested; no invocation |
| headless | `compare_programs_documentation` | False | False | False | 0 | untested; no invocation |
| headless | `configure_analyzer` | True | False | False | 1 | failed: listed ASCII Strings refused as not found; no setting change proved; phase5/calls.json#5 ERROR |
| headless | `connect_instance` | False | False | False | 0 | untested; no invocation |
| headless | `convert_number` | False | False | False | 0 | untested; no invocation |
| headless | `create_data_type_category` | False | False | False | 0 | untested; no invocation |
| headless | `create_derived_type` | False | False | False | 0 | untested; no invocation |
| headless | `create_enum` | True | True | True | 2 | verified-bounded; ./calls.json#29 ERROR, phase2/calls.json#29 ERROR, phase3/calls.json#1 |
| headless | `create_folder` | False | False | False | 0 | untested; no invocation |
| headless | `create_function` | True | True | False | 1 | verified-bounded; ./calls.json#13, phase2/calls.json#13 ERROR, phase4/calls.json#4, phase7/calls.json#4, phase7/calls.json#5 |
| headless | `create_function_signature` | False | False | False | 0 | untested; no invocation |
| headless | `create_label` | True | True | False | 1 | verified-bounded; ./calls.json#27, phase2/calls.json#27 ERROR |
| headless | `create_memory_block` | True | True | True | 0 | verified-bounded; phase3/calls.json#4 |
| headless | `create_project` | False | False | False | 0 | untested; no invocation |
| headless | `create_property_map` | False | False | False | 0 | untested; no invocation |
| headless | `create_struct` | True | True | True | 2 | verified-bounded; ./calls.json#31 ERROR, phase2/calls.json#31 ERROR, phase3/calls.json#2 |
| headless | `create_union` | False | False | False | 0 | untested; no invocation |
| headless | `decompile_tree_configure` | False | False | False | 0 | untested; no invocation |
| headless | `decompile_tree_create` | False | False | False | 0 | untested; no invocation |
| headless | `decompile_tree_delete` | False | False | False | 0 | untested; no invocation |
| headless | `decompile_tree_pin_module` | False | False | False | 0 | untested; no invocation |
| headless | `decompile_tree_run` | False | False | False | 0 | untested; no invocation |
| headless | `decompile_tree_status` | False | False | False | 0 | untested; no invocation |
| headless | `delete_bookmark` | False | False | False | 0 | untested; no invocation |
| headless | `delete_data_type` | False | False | False | 0 | untested; no invocation |
| headless | `delete_file` | False | False | False | 0 | untested; no invocation |
| headless | `delete_function` | False | False | False | 0 | untested; no invocation |
| headless | `delete_function_tag` | False | False | False | 0 | untested; no invocation |
| headless | `delete_label` | False | False | False | 0 | untested; no invocation |
| headless | `delete_project` | False | False | False | 0 | untested; no invocation |
| headless | `delete_property_map` | False | False | False | 0 | untested; no invocation |
| headless | `detect_array_bounds` | False | False | False | 0 | untested; no invocation |
| headless | `detect_crypto_constants` | False | False | False | 0 | untested; no invocation |
| headless | `detect_malware_behaviors` | False | False | False | 0 | untested; no invocation |
| headless | `diff_functions` | True | True | False | 0 | verified-bounded; phase5/calls.json#9 |
| headless | `disassemble_bytes` | True | True | False | 0 | verified-bounded; ./calls.json#12, phase2/calls.json#12, phase4/calls.json#3, phase7/calls.json#3 |
| headless | `disassemble_function` | False | False | False | 0 | untested; no invocation |
| headless | `emulate_function` | True | True | False | 1 | verified-bounded; 16-bit FAILED fixed stack outside address space; 32-bit deterministic only; phase3/calls.json#8 ERROR, phase4/calls.json#5, phase6/calls.json#7, phase6/calls.json#8, tcp/calls.json#3 |
| headless | `emulate_hash_batch` | False | False | False | 0 | untested; no invocation |
| headless | `exit_ghidra` | False | False | False | 0 | untested; no invocation |
| headless | `export_program` | False | False | False | 0 | untested; no invocation |
| headless | `extract_iocs_with_context` | False | False | False | 0 | untested; no invocation |
| headless | `find_anti_analysis_techniques` | False | False | False | 0 | untested; no invocation |
| headless | `find_code_gaps` | False | False | False | 0 | untested; no invocation |
| headless | `find_data_types` | False | False | False | 0 | untested; no invocation |
| headless | `find_dead_code` | False | False | False | 0 | untested; no invocation |
| headless | `find_functions` | True | True | False | 0 | verified-bounded; ./calls.json#14, ./calls.json#15, phase2/calls.json#14, phase2/calls.json#15 |
| headless | `find_next_undefined_function` | False | False | False | 0 | untested; no invocation |
| headless | `find_similar_functions` | False | False | False | 0 | untested; no invocation |
| headless | `find_similar_functions_fuzzy` | False | False | False | 0 | untested; no invocation |
| headless | `find_type_users` | False | False | False | 0 | untested; no invocation |
| headless | `find_undocumented_by_string` | False | False | False | 0 | untested; no invocation |
| headless | `force_decompile` | True | True | False | 0 | verified-bounded; ./calls.json#17, phase2/calls.json#17 |
| headless | `get_address_spaces` | True | True | False | 0 | verified-bounded; ./calls.json#10, phase2/calls.json#10 |
| headless | `get_assembly_context` | False | False | False | 0 | untested; no invocation |
| headless | `get_change_token` | False | False | False | 0 | untested; no invocation |
| headless | `get_comment` | True | True | False | 0 | verified-bounded; ./calls.json#40, phase2/calls.json#40, phase3/calls.json#14, phase4/calls.json#11 |
| headless | `get_entry_points` | True | True | False | 0 | verified-bounded; ./calls.json#9, phase2/calls.json#9 |
| headless | `get_enum_values` | True | True | False | 4 | verified-bounded; ./calls.json#30 ERROR, ./calls.json#42 ERROR, phase2/calls.json#30 ERROR, phase2/calls.json#42 ERROR, phase3/calls.json#12 |
| headless | `get_external_location` | False | False | False | 0 | untested; no invocation |
| headless | `get_field_access_context` | False | False | False | 0 | untested; no invocation |
| headless | `get_full_call_graph` | False | False | False | 0 | untested; no invocation |
| headless | `get_function_call_graph` | True | True | False | 0 | verified-bounded; ./calls.json#21, phase2/calls.json#21, phase7/calls.json#8 |
| headless | `get_function_count` | False | False | False | 0 | untested; no invocation |
| headless | `get_function_documentation` | False | False | False | 0 | untested; no invocation |
| headless | `get_function_hash` | False | False | False | 0 | untested; no invocation |
| headless | `get_function_pcode` | True | True | False | 0 | verified-bounded; ./calls.json#18, phase2/calls.json#18 |
| headless | `get_functions` | True | True | False | 0 | verified-bounded; ./calls.json#16, phase2/calls.json#16, phase3/calls.json#16, phase4/calls.json#12, phase6/calls.json#6, phase7/calls.json#6, phase7/calls.json#7, final-readback/calls.json#1, final-readback/calls.json#4 |
| headless | `get_language_metadata` | False | False | False | 0 | untested; no invocation |
| headless | `get_metadata` | True | True | False | 2 | verified-bounded; ./calls.json#7 ERROR, ./calls.json#8, ./calls.json#37, phase2/calls.json#7 ERROR, phase2/calls.json#8, phase2/calls.json#37, phase4/calls.json#2, tcp/calls.json#2 |
| headless | `get_program_options` | False | False | False | 0 | untested; no invocation |
| headless | `get_project_info` | True | True | False | 0 | verified-bounded; ./calls.json#4, phase2/calls.json#4 |
| headless | `get_property` | False | False | False | 0 | untested; no invocation |
| headless | `get_struct_layout` | True | True | False | 4 | verified-bounded; ./calls.json#32 ERROR, ./calls.json#43 ERROR, phase2/calls.json#32 ERROR, phase2/calls.json#43 ERROR, phase3/calls.json#13 |
| headless | `get_type_size` | False | False | False | 0 | untested; no invocation |
| headless | `get_ui_cursor` | False | False | False | 0 | untested; no invocation |
| headless | `get_valid_data_types` | False | False | False | 0 | untested; no invocation |
| headless | `get_xrefs_from` | True | True | False | 0 | verified-bounded; ./calls.json#20, phase2/calls.json#20 |
| headless | `get_xrefs_to` | True | True | False | 0 | verified-bounded; ./calls.json#19, phase2/calls.json#19, phase5/calls.json#3, phase7/calls.json#9 |
| headless | `import_data_types` | False | False | False | 0 | untested; no invocation |
| headless | `import_file` | True | True | False | 1 | verified-bounded; phase4/calls.json#1, phase7/calls.json#2, phase7/calls.json#13 ERROR |
| headless | `import_program` | False | False | False | 0 | untested; no invocation |
| headless | `inspect_memory_content` | False | False | False | 0 | untested; no invocation |
| headless | `list_analyzers` | True | False | False | 0 | invoked-unverified; ./calls.json#33, phase2/calls.json#33 |
| headless | `list_bookmarks` | True | True | False | 0 | verified-bounded; ./calls.json#41, phase2/calls.json#41 |
| headless | `list_calling_conventions` | False | False | False | 0 | untested; no invocation |
| headless | `list_class_members` | False | False | False | 0 | untested; no invocation |
| headless | `list_data_items_by_xrefs` | False | False | False | 0 | untested; no invocation |
| headless | `list_function_tags` | False | False | False | 0 | untested; no invocation |
| headless | `list_globals` | False | False | False | 0 | untested; no invocation |
| headless | `list_instances` | True | True | False | 0 | verified-bounded; ./calls.json#1, phase2/calls.json#1, tcp/calls.json#1 |
| headless | `list_open_programs` | True | True | False | 0 | verified-bounded; ./calls.json#3, phase2/calls.json#3 |
| headless | `list_program_items` | True | True | False | 1 | verified-bounded; ./calls.json#23, ./calls.json#24, phase2/calls.json#23, phase2/calls.json#24, phase6/calls.json#2 ERROR, final-readback/calls.json#2 |
| headless | `list_project_files` | True | True | False | 0 | verified-bounded; ./calls.json#2, phase2/calls.json#2 |
| headless | `list_projects` | False | False | False | 0 | untested; no invocation |
| headless | `list_properties` | False | False | False | 0 | untested; no invocation |
| headless | `list_scripts` | False | False | False | 0 | untested; no invocation |
| headless | `list_shadowed_globals` | False | False | False | 0 | untested; no invocation |
| headless | `list_strings` | True | True | False | 0 | verified-bounded; ./calls.json#22, phase2/calls.json#22, phase7/calls.json#11, final-readback/calls.json#3 |
| headless | `list_tool_groups` | False | False | False | 0 | untested; no invocation |
| headless | `load_tool_group` | True | True | False | 0 | verified-bounded; ./calls.json#0, phase2/calls.json#0, phase3/calls.json#0, phase4/calls.json#0, phase5/calls.json#0, phase6/calls.json#0, phase7/calls.json#0, tcp/calls.json#0, final-readback/calls.json#0 |
| headless | `mcp_health` | False | False | False | 0 | untested; no invocation |
| headless | `mcp_schema` | False | False | False | 0 | untested; no invocation |
| headless | `merge_program_documentation` | False | False | False | 0 | untested; no invocation |
| headless | `modify_struct_field` | False | False | False | 0 | untested; no invocation |
| headless | `move_data_type_to_category` | False | False | False | 0 | untested; no invocation |
| headless | `move_file` | False | False | False | 0 | untested; no invocation |
| headless | `move_folder` | False | False | False | 0 | untested; no invocation |
| headless | `open_program` | True | True | False | 0 | verified-bounded; ./calls.json#5, ./calls.json#6, ./calls.json#39, phase2/calls.json#5, phase2/calls.json#6, phase2/calls.json#39, phase3/calls.json#11, phase4/calls.json#10, phase6/calls.json#5 |
| headless | `open_project` | False | False | False | 0 | untested; no invocation |
| headless | `partition_program` | False | False | False | 0 | untested; no invocation |
| headless | `read_memory` | True | True | False | 0 | verified-bounded; ./calls.json#11, phase2/calls.json#11, phase3/calls.json#15 |
| headless | `reanalyze` | False | False | False | 0 | untested; no invocation |
| headless | `recreate_struct` | False | False | False | 0 | untested; no invocation |
| headless | `remove_function_tag` | False | False | False | 0 | untested; no invocation |
| headless | `remove_program_option` | False | False | False | 0 | untested; no invocation |
| headless | `remove_property` | False | False | False | 0 | untested; no invocation |
| headless | `remove_reference` | False | False | False | 0 | untested; no invocation |
| headless | `remove_struct_field` | False | False | False | 0 | untested; no invocation |
| headless | `rename_data_type` | False | False | False | 0 | untested; no invocation |
| headless | `rename_function` | True | True | True | 1 | verified-bounded; phase5/calls.json#1 ERROR, phase6/calls.json#1 |
| headless | `rename_symbol` | False | False | False | 0 | untested; no invocation |
| headless | `rename_variables` | False | False | False | 0 | untested; no invocation |
| headless | `resize_struct` | False | False | False | 0 | untested; no invocation |
| headless | `resolve_duplicate_type` | False | False | False | 0 | untested; no invocation |
| headless | `restore_project` | False | False | False | 0 | untested; no invocation |
| headless | `run_analysis` | True | True | False | 0 | verified-bounded; phase5/calls.json#6, phase7/calls.json#10 |
| headless | `run_ghidra_script` | False | False | False | 0 | untested; no invocation |
| headless | `run_script_inline` | True | False | False | 2 | policy-disabled; refusal observed; ./calls.json#35 ERROR, phase2/calls.json#35 ERROR |
| headless | `save_all_programs` | False | False | False | 0 | untested; no invocation |
| headless | `save_program` | True | True | False | 0 | verified-bounded; ./calls.json#36, phase2/calls.json#36, phase3/calls.json#9, phase4/calls.json#8, phase5/calls.json#8, phase6/calls.json#3, phase7/calls.json#12 |
| headless | `search_byte_patterns` | True | True | False | 0 | verified-bounded; ./calls.json#25, phase2/calls.json#25 |
| headless | `search_instructions` | False | False | False | 0 | untested; no invocation |
| headless | `search_strings` | True | False | False | 0 | invoked-unverified; phase5/calls.json#4 |
| headless | `search_tools` | True | True | False | 0 | verified-bounded; phase7/calls.json#1 |
| headless | `server_admin_set_permissions` | False | False | False | 0 | untested; no invocation |
| headless | `server_admin_terminate_all_checkouts` | False | False | False | 0 | untested; no invocation |
| headless | `server_admin_terminate_checkout` | False | False | False | 0 | untested; no invocation |
| headless | `server_admin_users` | False | False | False | 0 | untested; no invocation |
| headless | `server_authenticate` | False | False | False | 0 | untested; no invocation |
| headless | `server_checkouts` | False | False | False | 0 | untested; no invocation |
| headless | `server_connect` | False | False | False | 0 | untested; no invocation |
| headless | `server_disconnect` | False | False | False | 0 | untested; no invocation |
| headless | `server_repositories` | True | False | False | 1 | backend-unsupported in disconnected local session; refusal observed, auth untested; phase5/calls.json#11 ERROR |
| headless | `server_repository_create` | False | False | False | 0 | untested; no invocation |
| headless | `server_repository_file` | False | False | False | 0 | untested; no invocation |
| headless | `server_repository_files` | False | False | False | 0 | untested; no invocation |
| headless | `server_status` | True | True | False | 0 | verified-bounded; phase5/calls.json#10 |
| headless | `server_version_control_add` | False | False | False | 0 | untested; no invocation |
| headless | `server_version_control_checkout` | False | False | False | 0 | untested; no invocation |
| headless | `server_version_control_undo_checkout` | False | False | False | 0 | untested; no invocation |
| headless | `server_version_history` | False | False | False | 0 | untested; no invocation |
| headless | `set_bookmark` | True | True | True | 0 | verified-bounded; ./calls.json#28, phase2/calls.json#28 |
| headless | `set_comment` | True | True | True | 0 | verified-bounded; ./calls.json#26, phase2/calls.json#26 |
| headless | `set_equate` | False | False | False | 0 | untested; no invocation |
| headless | `set_function_no_return` | False | False | False | 0 | untested; no invocation |
| headless | `set_function_prototype` | True | True | True | 0 | verified-bounded; phase3/calls.json#5, phase4/calls.json#7 |
| headless | `set_function_tag_comment` | False | False | False | 0 | untested; no invocation |
| headless | `set_function_this_type` | False | False | False | 0 | untested; no invocation |
| headless | `set_global` | False | False | False | 0 | untested; no invocation |
| headless | `set_image_base` | False | False | False | 0 | untested; no invocation |
| headless | `set_memory_block` | False | False | False | 0 | untested; no invocation |
| headless | `set_program_option` | False | False | False | 0 | untested; no invocation |
| headless | `set_property` | False | False | False | 0 | untested; no invocation |
| headless | `set_variable_storage` | False | False | False | 0 | untested; no invocation |
| headless | `set_variable_type` | False | False | False | 0 | untested; no invocation |
| headless | `set_variables` | False | False | False | 0 | untested; no invocation |
| headless | `suggest_field_names` | False | False | False | 0 | untested; no invocation |
| headless | `switch_program` | False | False | False | 0 | untested; no invocation |
| headless | `unload_tool_group` | False | False | False | 0 | untested; no invocation |
| headless | `validate_data_type` | False | False | False | 0 | untested; no invocation |
| headless | `validate_function_prototype` | False | False | False | 0 | untested; no invocation |
| gui | `add_function_tag` | False | False | False | 0 | untested; no invocation |
| gui | `add_memory_reference` | False | False | False | 0 | untested; no invocation |
| gui | `add_struct_field` | False | False | False | 0 | untested; no invocation |
| gui | `analysis_status` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_api_call_chains` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_call_graph` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_control_flow` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_data_region` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_dataflow` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_for_documentation` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_function_complete` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_function_completeness` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_global_completeness` | False | False | False | 0 | untested; no invocation |
| gui | `analyze_struct_field_usage` | False | False | False | 0 | untested; no invocation |
| gui | `apply_data_classification` | False | False | False | 0 | untested; no invocation |
| gui | `apply_data_type` | False | False | False | 0 | untested; no invocation |
| gui | `apply_documentation` | False | False | False | 0 | untested; no invocation |
| gui | `archive_ingest_function` | False | False | False | 0 | untested; no invocation |
| gui | `archive_ingest_program` | False | False | False | 0 | untested; no invocation |
| gui | `archive_project` | False | False | False | 0 | untested; no invocation |
| gui | `audit_global` | False | False | False | 0 | untested; no invocation |
| gui | `audit_globals_in_function` | False | False | False | 0 | untested; no invocation |
| gui | `batch_rename_function_components` | False | False | False | 0 | untested; no invocation |
| gui | `batch_set_comments` | False | False | False | 0 | untested; no invocation |
| gui | `batch_string_anchor_report` | False | False | False | 0 | untested; no invocation |
| gui | `bulk_fuzzy_match` | False | False | False | 0 | untested; no invocation |
| gui | `can_rename_at_address` | False | False | False | 0 | untested; no invocation |
| gui | `check_connection` | False | False | False | 0 | untested; no invocation |
| gui | `check_tools` | False | False | False | 0 | untested; no invocation |
| gui | `checkin_program` | False | False | False | 0 | untested; no invocation |
| gui | `clear_flow_and_repair` | False | False | False | 0 | untested; no invocation |
| gui | `clear_function_comments` | False | False | False | 0 | untested; no invocation |
| gui | `clear_instruction_flow_override` | False | False | False | 0 | untested; no invocation |
| gui | `clone_data_type` | False | False | False | 0 | untested; no invocation |
| gui | `close_program` | False | False | False | 0 | untested; no invocation |
| gui | `compare_programs_documentation` | False | False | False | 0 | untested; no invocation |
| gui | `configure_analyzer` | False | False | False | 0 | untested; no invocation |
| gui | `connect_instance` | False | False | False | 0 | untested; no invocation |
| gui | `convert_number` | False | False | False | 0 | untested; no invocation |
| gui | `create_data_type_category` | False | False | False | 0 | untested; no invocation |
| gui | `create_derived_type` | False | False | False | 0 | untested; no invocation |
| gui | `create_enum` | False | False | False | 0 | untested; no invocation |
| gui | `create_folder` | False | False | False | 0 | untested; no invocation |
| gui | `create_function` | False | False | False | 0 | untested; no invocation |
| gui | `create_function_signature` | False | False | False | 0 | untested; no invocation |
| gui | `create_label` | False | False | False | 0 | untested; no invocation |
| gui | `create_memory_block` | False | False | False | 0 | untested; no invocation |
| gui | `create_property_map` | False | False | False | 0 | untested; no invocation |
| gui | `create_struct` | False | False | False | 0 | untested; no invocation |
| gui | `create_union` | False | False | False | 0 | untested; no invocation |
| gui | `debugger_dynamic_to_static` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_interrupt` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_launch` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_launch_offers` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_list_breakpoints` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_modules` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_read_memory` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_registers` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_remove_breakpoint` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_resume` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_set_breakpoint` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_stack_trace` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_static_to_dynamic` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_status` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_step` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `debugger_traces` | False | False | False | 0 | untested; GUI TraceRMI delegated; external proxy OFF is not backend disable; no invocation |
| gui | `decompile_tree_configure` | False | False | False | 0 | untested; no invocation |
| gui | `decompile_tree_create` | False | False | False | 0 | untested; no invocation |
| gui | `decompile_tree_delete` | False | False | False | 0 | untested; no invocation |
| gui | `decompile_tree_pin_module` | False | False | False | 0 | untested; no invocation |
| gui | `decompile_tree_run` | False | False | False | 0 | untested; no invocation |
| gui | `decompile_tree_status` | False | False | False | 0 | untested; no invocation |
| gui | `delete_bookmark` | False | False | False | 0 | untested; no invocation |
| gui | `delete_data_type` | False | False | False | 0 | untested; no invocation |
| gui | `delete_file` | False | False | False | 0 | untested; no invocation |
| gui | `delete_function` | False | False | False | 0 | untested; no invocation |
| gui | `delete_function_tag` | False | False | False | 0 | untested; no invocation |
| gui | `delete_label` | False | False | False | 0 | untested; no invocation |
| gui | `delete_property_map` | False | False | False | 0 | untested; no invocation |
| gui | `detect_array_bounds` | False | False | False | 0 | untested; no invocation |
| gui | `detect_crypto_constants` | False | False | False | 0 | untested; no invocation |
| gui | `detect_malware_behaviors` | False | False | False | 0 | untested; no invocation |
| gui | `diff_functions` | False | False | False | 0 | untested; no invocation |
| gui | `disassemble_bytes` | False | False | False | 0 | untested; no invocation |
| gui | `disassemble_function` | False | False | False | 0 | untested; no invocation |
| gui | `emulate_function` | False | False | False | 0 | untested; no invocation |
| gui | `emulate_hash_batch` | False | False | False | 0 | untested; no invocation |
| gui | `exit_ghidra` | False | False | False | 0 | untested; no invocation |
| gui | `export_program` | False | False | False | 0 | untested; no invocation |
| gui | `extract_iocs_with_context` | False | False | False | 0 | untested; no invocation |
| gui | `find_anti_analysis_techniques` | False | False | False | 0 | untested; no invocation |
| gui | `find_code_gaps` | False | False | False | 0 | untested; no invocation |
| gui | `find_data_types` | False | False | False | 0 | untested; no invocation |
| gui | `find_dead_code` | False | False | False | 0 | untested; no invocation |
| gui | `find_functions` | False | False | False | 0 | untested; no invocation |
| gui | `find_next_undefined_function` | False | False | False | 0 | untested; no invocation |
| gui | `find_similar_functions` | False | False | False | 0 | untested; no invocation |
| gui | `find_similar_functions_fuzzy` | False | False | False | 0 | untested; no invocation |
| gui | `find_type_users` | False | False | False | 0 | untested; no invocation |
| gui | `find_undocumented_by_string` | False | False | False | 0 | untested; no invocation |
| gui | `force_decompile` | False | False | False | 0 | untested; no invocation |
| gui | `get_address_spaces` | False | False | False | 0 | untested; no invocation |
| gui | `get_assembly_context` | False | False | False | 0 | untested; no invocation |
| gui | `get_change_token` | False | False | False | 0 | untested; no invocation |
| gui | `get_comment` | False | False | False | 0 | untested; no invocation |
| gui | `get_entry_points` | False | False | False | 0 | untested; no invocation |
| gui | `get_enum_values` | False | False | False | 0 | untested; no invocation |
| gui | `get_external_location` | False | False | False | 0 | untested; no invocation |
| gui | `get_field_access_context` | False | False | False | 0 | untested; no invocation |
| gui | `get_full_call_graph` | False | False | False | 0 | untested; no invocation |
| gui | `get_function_call_graph` | False | False | False | 0 | untested; no invocation |
| gui | `get_function_count` | False | False | False | 0 | untested; no invocation |
| gui | `get_function_documentation` | False | False | False | 0 | untested; no invocation |
| gui | `get_function_hash` | False | False | False | 0 | untested; no invocation |
| gui | `get_function_pcode` | False | False | False | 0 | untested; no invocation |
| gui | `get_functions` | False | False | False | 0 | untested; no invocation |
| gui | `get_language_metadata` | False | False | False | 0 | untested; no invocation |
| gui | `get_metadata` | False | False | False | 0 | untested; no invocation |
| gui | `get_program_options` | False | False | False | 0 | untested; no invocation |
| gui | `get_project_info` | False | False | False | 0 | untested; no invocation |
| gui | `get_property` | False | False | False | 0 | untested; no invocation |
| gui | `get_struct_layout` | False | False | False | 0 | untested; no invocation |
| gui | `get_type_size` | False | False | False | 0 | untested; no invocation |
| gui | `get_ui_cursor` | False | False | False | 0 | untested; no invocation |
| gui | `get_valid_data_types` | False | False | False | 0 | untested; no invocation |
| gui | `get_xrefs_from` | False | False | False | 0 | untested; no invocation |
| gui | `get_xrefs_to` | False | False | False | 0 | untested; no invocation |
| gui | `import_data_types` | False | False | False | 0 | untested; no invocation |
| gui | `import_file` | False | False | False | 0 | untested; no invocation |
| gui | `import_program` | False | False | False | 0 | untested; no invocation |
| gui | `inspect_memory_content` | False | False | False | 0 | untested; no invocation |
| gui | `list_analyzers` | False | False | False | 0 | untested; no invocation |
| gui | `list_bookmarks` | False | False | False | 0 | untested; no invocation |
| gui | `list_calling_conventions` | False | False | False | 0 | untested; no invocation |
| gui | `list_class_members` | False | False | False | 0 | untested; no invocation |
| gui | `list_data_items_by_xrefs` | False | False | False | 0 | untested; no invocation |
| gui | `list_function_tags` | False | False | False | 0 | untested; no invocation |
| gui | `list_globals` | False | False | False | 0 | untested; no invocation |
| gui | `list_instances` | True | True | False | 0 | verified-bounded; gui-catalog/calls.json#1 |
| gui | `list_open_programs` | False | False | False | 0 | untested; no invocation |
| gui | `list_program_items` | False | False | False | 0 | untested; no invocation |
| gui | `list_project_files` | False | False | False | 0 | untested; no invocation |
| gui | `list_properties` | False | False | False | 0 | untested; no invocation |
| gui | `list_scripts` | False | False | False | 0 | untested; no invocation |
| gui | `list_shadowed_globals` | False | False | False | 0 | untested; no invocation |
| gui | `list_strings` | False | False | False | 0 | untested; no invocation |
| gui | `list_tool_groups` | False | False | False | 0 | untested; no invocation |
| gui | `load_tool_group` | True | True | False | 0 | verified-bounded; gui-catalog/calls.json#0 |
| gui | `mcp_health` | False | False | False | 0 | untested; no invocation |
| gui | `mcp_schema` | False | False | False | 0 | untested; no invocation |
| gui | `merge_program_documentation` | False | False | False | 0 | untested; no invocation |
| gui | `modify_struct_field` | False | False | False | 0 | untested; no invocation |
| gui | `move_data_type_to_category` | False | False | False | 0 | untested; no invocation |
| gui | `move_file` | False | False | False | 0 | untested; no invocation |
| gui | `move_folder` | False | False | False | 0 | untested; no invocation |
| gui | `open_program` | False | False | False | 0 | untested; no invocation |
| gui | `open_project` | False | False | False | 0 | untested; no invocation |
| gui | `partition_program` | False | False | False | 0 | untested; no invocation |
| gui | `prompt_policy` | False | False | False | 0 | untested; no invocation |
| gui | `read_memory` | False | False | False | 0 | untested; no invocation |
| gui | `reanalyze` | False | False | False | 0 | untested; no invocation |
| gui | `recreate_struct` | False | False | False | 0 | untested; no invocation |
| gui | `remove_function_tag` | False | False | False | 0 | untested; no invocation |
| gui | `remove_program_option` | False | False | False | 0 | untested; no invocation |
| gui | `remove_property` | False | False | False | 0 | untested; no invocation |
| gui | `remove_reference` | False | False | False | 0 | untested; no invocation |
| gui | `remove_struct_field` | False | False | False | 0 | untested; no invocation |
| gui | `rename_data_type` | False | False | False | 0 | untested; no invocation |
| gui | `rename_function` | False | False | False | 0 | untested; no invocation |
| gui | `rename_symbol` | False | False | False | 0 | untested; no invocation |
| gui | `rename_variables` | False | False | False | 0 | untested; no invocation |
| gui | `resize_struct` | False | False | False | 0 | untested; no invocation |
| gui | `resolve_duplicate_type` | False | False | False | 0 | untested; no invocation |
| gui | `restore_project` | False | False | False | 0 | untested; no invocation |
| gui | `run_analysis` | False | False | False | 0 | untested; no invocation |
| gui | `run_ghidra_script` | False | False | False | 0 | untested; no invocation |
| gui | `run_script_inline` | False | False | False | 0 | policy-disabled; untested refusal; no invocation |
| gui | `save_all_programs` | False | False | False | 0 | untested; no invocation |
| gui | `save_program` | False | False | False | 0 | untested; no invocation |
| gui | `search_byte_patterns` | False | False | False | 0 | untested; no invocation |
| gui | `search_instructions` | False | False | False | 0 | untested; no invocation |
| gui | `search_strings` | False | False | False | 0 | untested; no invocation |
| gui | `search_tools` | False | False | False | 0 | untested; no invocation |
| gui | `server_admin_set_permissions` | False | False | False | 0 | untested; no invocation |
| gui | `server_admin_terminate_all_checkouts` | False | False | False | 0 | untested; no invocation |
| gui | `server_admin_terminate_checkout` | False | False | False | 0 | untested; no invocation |
| gui | `server_admin_users` | False | False | False | 0 | untested; no invocation |
| gui | `server_authenticate` | False | False | False | 0 | untested; no invocation |
| gui | `server_checkouts` | False | False | False | 0 | untested; no invocation |
| gui | `server_connect` | False | False | False | 0 | untested; no invocation |
| gui | `server_disconnect` | False | False | False | 0 | untested; no invocation |
| gui | `server_repositories` | False | False | False | 0 | untested; no invocation |
| gui | `server_repository_create` | False | False | False | 0 | untested; no invocation |
| gui | `server_repository_file` | False | False | False | 0 | untested; no invocation |
| gui | `server_repository_files` | False | False | False | 0 | untested; no invocation |
| gui | `server_status` | False | False | False | 0 | untested; no invocation |
| gui | `server_version_control_add` | False | False | False | 0 | untested; no invocation |
| gui | `server_version_control_checkout` | False | False | False | 0 | untested; no invocation |
| gui | `server_version_control_undo_checkout` | False | False | False | 0 | untested; no invocation |
| gui | `server_version_history` | False | False | False | 0 | untested; no invocation |
| gui | `set_bookmark` | False | False | False | 0 | untested; no invocation |
| gui | `set_comment` | False | False | False | 0 | untested; no invocation |
| gui | `set_equate` | False | False | False | 0 | untested; no invocation |
| gui | `set_function_no_return` | False | False | False | 0 | untested; no invocation |
| gui | `set_function_prototype` | False | False | False | 0 | untested; no invocation |
| gui | `set_function_tag_comment` | False | False | False | 0 | untested; no invocation |
| gui | `set_function_this_type` | False | False | False | 0 | untested; no invocation |
| gui | `set_global` | False | False | False | 0 | untested; no invocation |
| gui | `set_image_base` | False | False | False | 0 | untested; no invocation |
| gui | `set_memory_block` | False | False | False | 0 | untested; no invocation |
| gui | `set_program_option` | False | False | False | 0 | untested; no invocation |
| gui | `set_property` | False | False | False | 0 | untested; no invocation |
| gui | `set_variable_storage` | False | False | False | 0 | untested; no invocation |
| gui | `set_variable_type` | False | False | False | 0 | untested; no invocation |
| gui | `set_variables` | False | False | False | 0 | untested; no invocation |
| gui | `suggest_field_names` | False | False | False | 0 | untested; no invocation |
| gui | `switch_program` | False | False | False | 0 | untested; no invocation |
| gui | `tool_goto_address` | False | False | False | 0 | untested; no invocation |
| gui | `tool_running_tools` | False | False | False | 0 | untested; no invocation |
| gui | `unload_tool_group` | False | False | False | 0 | untested; no invocation |
| gui | `validate_data_type` | False | False | False | 0 | untested; no invocation |
| gui | `validate_function_prototype` | False | False | False | 0 | untested; no invocation |
