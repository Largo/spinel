//! commonmarker for Fluxpinel: the Rust side.
//!
//! The gem commonmarker binds comrak to CRuby with the crates magnus and
//! rb-sys, which need CRuby's own headers and object layout. This crate puts
//! the same comrak calls behind a plain C interface; glue.c beside it defines
//! the gem's methods with them. The option names, their checks and the error
//! texts follow the gem's ext/commonmarker/src/options.rs and plugins.rs.

use std::collections::HashMap;
use std::ffi::{c_char, c_int, c_void, CStr};
use std::fmt;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::{Path, PathBuf};
use std::sync::{Arc, LazyLock, Mutex, OnceLock, PoisonError};

use comrak::html::{self, ChildRendering, Context};
use comrak::plugins::syntect::{SyntectAdapter, SyntectAdapterBuilder};
use comrak::{parse_document, Arena, Node};
use syntect::highlighting::ThemeSet;

const DEFAULT_MAX_NESTING_DEPTH: usize = 1000;

static DEFAULT_OPTIONS: LazyLock<comrak::Options> = LazyLock::new(comrak::Options::default);

/// What glue.c found a Ruby value to be.
const TAG_NIL: c_int = 0;
const TAG_FALSE: c_int = 1;
const TAG_TRUE: c_int = 2;
const TAG_INTEGER: c_int = 3;
const TAG_STRING: c_int = 4;
const TAG_SYMBOL: c_int = 5;

/// Which exception glue.c raises: the first byte of an error text.
const ERR_TYPE: char = 'T';
const ERR_ARG: char = 'A';
const ERR_RUNTIME: char = 'R';
const ERR_ENCODING: char = 'E';
const ERR_NESTING: char = 'N';

pub struct Config {
    options: comrak::Options<'static>,
    max_nesting_depth: usize,
    syntax_highlighter: Option<Arc<SyntectAdapter>>,
}

impl Config {
    fn plugins(&self) -> comrak::options::Plugins<'_> {
        let mut plugins = comrak::options::Plugins::default();
        if let Some(adapter) = self.syntax_highlighter.as_deref() {
            plugins.render.codefence_syntax_highlighter = Some(adapter);
        }
        plugins
    }
}

/// A Ruby value as glue.c hands it over. `text` is the String or Symbol, and
/// the class name of anything else.
struct Val<'a> {
    tag: c_int,
    text: &'a str,
    number: i64,
}

type Failure = String;

fn fail(kind: char, text: String) -> Failure {
    format!("{kind}{text}")
}

impl Val<'_> {
    fn class_name(&self) -> &str {
        match self.tag {
            TAG_NIL => "NilClass",
            TAG_FALSE => "FalseClass",
            TAG_TRUE => "TrueClass",
            TAG_INTEGER => "Integer",
            TAG_STRING => "String",
            TAG_SYMBOL => "Symbol",
            _ => self.text,
        }
    }

    fn bool(&self, category: &str, key: &str, default_for_nil: bool) -> Result<bool, Failure> {
        match self.tag {
            TAG_NIL => Ok(default_for_nil),
            TAG_TRUE => Ok(true),
            TAG_FALSE => Ok(false),
            _ => Err(fail(
                ERR_TYPE,
                format!(
                    "{category} option `:{key}` must be Boolean; got {}",
                    self.class_name()
                ),
            )),
        }
    }

    fn usize(&self, category: &str, key: &str, default_for_nil: usize) -> Result<usize, Failure> {
        match self.tag {
            TAG_NIL => Ok(default_for_nil),
            TAG_INTEGER => usize::try_from(self.number).map_err(|_| {
                fail(
                    ERR_ARG,
                    format!(
                        "{category} option `:{key}` must be a non-negative Integer; got {}",
                        self.number
                    ),
                )
            }),
            _ => Err(fail(
                ERR_TYPE,
                format!(
                    "{category} option `:{key}` must be Integer; got {}",
                    self.class_name()
                ),
            )),
        }
    }

    fn opt_string(&self, category: &str, key: &str) -> Result<Option<String>, Failure> {
        match self.tag {
            TAG_NIL => Ok(None),
            TAG_STRING => Ok(Some(self.text.to_string())),
            _ => Err(fail(
                ERR_TYPE,
                format!(
                    "{category} option `:{key}` must be String; got {}",
                    self.class_name()
                ),
            )),
        }
    }

    fn one_of(
        &self,
        category: &str,
        key: &str,
        allowed: &[&str],
    ) -> Result<Option<String>, Failure> {
        match self.tag {
            TAG_NIL => Ok(None),
            TAG_SYMBOL if allowed.contains(&self.text) => Ok(Some(self.text.to_string())),
            TAG_SYMBOL => Err(fail(
                ERR_ARG,
                format!(
                    "{category} option `:{key}` must be one of {}; got :{}",
                    allowed
                        .iter()
                        .map(|a| format!(":{a}"))
                        .collect::<Vec<_>>()
                        .join(", "),
                    self.text
                ),
            )),
            _ => Err(fail(
                ERR_TYPE,
                format!(
                    "{category} option `:{key}` must be Symbol; got {}",
                    self.class_name()
                ),
            )),
        }
    }
}

fn set_option(c: &mut Config, sec: &str, key: &str, v: &Val) -> Result<(), Failure> {
    let d = &*DEFAULT_OPTIONS;
    match (sec, key) {
        ("parse", "smart") => c.options.parse.smart = v.bool(sec, key, d.parse.smart)?,
        ("parse", "default_info_string") => c.options.parse.default_info_string = v.opt_string(sec, key)?,
        ("parse", "relaxed_tasklist_matching") => c.options.parse.relaxed_tasklist_matching = v.bool(sec, key, d.parse.relaxed_tasklist_matching)?,
        ("parse", "ignore_setext") => c.options.parse.ignore_setext = v.bool(sec, key, d.parse.ignore_setext)?,
        ("parse", "relaxed_autolinks") => c.options.parse.relaxed_autolinks = v.bool(sec, key, d.parse.relaxed_autolinks)?,
        ("parse", "leave_footnote_definitions") => c.options.parse.leave_footnote_definitions = v.bool(sec, key, d.parse.leave_footnote_definitions)?,
        ("parse", "sourcepos_chars") => c.options.parse.sourcepos_chars = v.bool(sec, key, d.parse.sourcepos_chars)?,
        ("parse", "max_nesting_depth") => c.max_nesting_depth = v.usize(sec, key, DEFAULT_MAX_NESTING_DEPTH)?,
        ("parse", "tasklist_in_table") => c.options.parse.tasklist_in_table = v.bool(sec, key, d.parse.tasklist_in_table)?,
        ("parse", "escaped_char_spans") => c.options.parse.escaped_char_spans = v.bool(sec, key, d.parse.escaped_char_spans)?,
        ("render", "hardbreaks") => c.options.render.hardbreaks = v.bool(sec, key, d.render.hardbreaks)?,
        ("render", "github_pre_lang") => c.options.render.github_pre_lang = v.bool(sec, key, d.render.github_pre_lang)?,
        ("render", "full_info_string") => c.options.render.full_info_string = v.bool(sec, key, d.render.full_info_string)?,
        ("render", "width") => c.options.render.width = v.usize(sec, key, d.render.width)?,
        ("render", "unsafe") => c.options.render.r#unsafe = v.bool(sec, key, d.render.r#unsafe)?,
        ("render", "escape") => c.options.render.escape = v.bool(sec, key, d.render.escape)?,
        ("render", "sourcepos") => c.options.render.sourcepos = v.bool(sec, key, d.render.sourcepos)?,
        ("render", "escaped_char_spans") => c.options.render.escaped_char_spans = v.bool(sec, key, d.render.escaped_char_spans)?,
        ("render", "ignore_empty_links") => c.options.render.ignore_empty_links = v.bool(sec, key, d.render.ignore_empty_links)?,
        ("render", "gfm_quirks") => c.options.render.gfm_quirks = v.bool(sec, key, d.render.gfm_quirks)?,
        ("render", "prefer_fenced") => c.options.render.prefer_fenced = v.bool(sec, key, d.render.prefer_fenced)?,
        ("render", "tasklist_classes") => c.options.render.tasklist_classes = v.bool(sec, key, d.render.tasklist_classes)?,
        ("render", "compact_html") => c.options.render.compact_html = v.bool(sec, key, d.render.compact_html)?,
        ("render", "figure_with_caption") => c.options.render.figure_with_caption = v.bool(sec, key, d.render.figure_with_caption)?,
        ("render", "ol_width") => c.options.render.ol_width = v.usize(sec, key, d.render.ol_width)?,
        ("render", "experimental_minimize_commonmark") => c.options.render.experimental_minimize_commonmark = v.bool(sec, key, d.render.experimental_minimize_commonmark)?,
        ("render", "attributes") => c.options.render.attributes = v.bool(sec, key, d.render.attributes)?,
        ("extension", "strikethrough") => c.options.extension.strikethrough = v.bool(sec, key, d.extension.strikethrough)?,
        ("extension", "table") => c.options.extension.table = v.bool(sec, key, d.extension.table)?,
        ("extension", "autolink") => c.options.extension.autolink = v.bool(sec, key, d.extension.autolink)?,
        ("extension", "tasklist") => c.options.extension.tasklist = v.bool(sec, key, d.extension.tasklist)?,
        ("extension", "superscript") => c.options.extension.superscript = v.bool(sec, key, d.extension.superscript)?,
        ("extension", "header_ids") => c.options.extension.header_id_prefix = v.opt_string(sec, key)?,
        ("extension", "header_id_prefix_in_href") => c.options.extension.header_id_prefix_in_href = v.bool(sec, key, d.extension.header_id_prefix_in_href)?,
        ("extension", "footnotes") => c.options.extension.footnotes = v.bool(sec, key, d.extension.footnotes)?,
        ("extension", "inline_footnotes") => c.options.extension.inline_footnotes = v.bool(sec, key, d.extension.inline_footnotes)?,
        ("extension", "description_lists") => c.options.extension.description_lists = v.bool(sec, key, d.extension.description_lists)?,
        ("extension", "front_matter_delimiter") => c.options.extension.front_matter_delimiter = v.opt_string(sec, key)?,
        ("extension", "multiline_block_quotes") => c.options.extension.multiline_block_quotes = v.bool(sec, key, d.extension.multiline_block_quotes)?,
        ("extension", "math_dollars") => c.options.extension.math_dollars = v.bool(sec, key, d.extension.math_dollars)?,
        ("extension", "math_code") => c.options.extension.math_code = v.bool(sec, key, d.extension.math_code)?,
        ("extension", "math_latex") => c.options.extension.math_latex = v.bool(sec, key, d.extension.math_latex)?,
        ("extension", "shortcodes") => c.options.extension.shortcodes = v.bool(sec, key, d.extension.shortcodes)?,
        ("extension", "wikilinks_title_after_pipe") => c.options.extension.wikilinks_title_after_pipe = v.bool(sec, key, d.extension.wikilinks_title_after_pipe)?,
        ("extension", "wikilinks_title_before_pipe") => c.options.extension.wikilinks_title_before_pipe = v.bool(sec, key, d.extension.wikilinks_title_before_pipe)?,
        ("extension", "underline") => c.options.extension.underline = v.bool(sec, key, d.extension.underline)?,
        ("extension", "spoiler") => c.options.extension.spoiler = v.bool(sec, key, d.extension.spoiler)?,
        ("extension", "greentext") => c.options.extension.greentext = v.bool(sec, key, d.extension.greentext)?,
        ("extension", "subscript") => c.options.extension.subscript = v.bool(sec, key, d.extension.subscript)?,
        ("extension", "subtext") => c.options.extension.subtext = v.bool(sec, key, d.extension.subtext)?,
        ("extension", "alerts") => c.options.extension.alerts = v.bool(sec, key, d.extension.alerts)?,
        ("extension", "cjk_friendly_emphasis") => c.options.extension.cjk_friendly_emphasis = v.bool(sec, key, d.extension.cjk_friendly_emphasis)?,
        ("extension", "highlight") => c.options.extension.highlight = v.bool(sec, key, d.extension.highlight)?,
        ("extension", "insert") => c.options.extension.insert = v.bool(sec, key, d.extension.insert)?,
        ("extension", "block_directive") => c.options.extension.block_directive = v.bool(sec, key, d.extension.block_directive)?,
        ("extension", "math_dollars_block") => c.options.extension.math_dollars_block = v.bool(sec, key, d.extension.math_dollars_block)?,
        ("extension", "wikilinks_ignore_embeds") => c.options.extension.wikilinks_ignore_embeds = v.bool(sec, key, d.extension.wikilinks_ignore_embeds)?,
        ("extension", "ofm_callouts") => c.options.extension.ofm_callouts = v.bool(sec, key, d.extension.ofm_callouts)?,
        ("extension", "ofm_comments") => c.options.extension.ofm_comments = v.bool(sec, key, d.extension.ofm_comments)?,
        ("extension", "ofm_block_ids") => c.options.extension.ofm_block_ids = v.bool(sec, key, d.extension.ofm_block_ids)?,
        ("extension", "header_attributes") => c.options.extension.header_attributes = v.bool(sec, key, d.extension.header_attributes)?,
        ("extension", "fenced_code_attributes") => c.options.extension.fenced_code_attributes = v.bool(sec, key, d.extension.fenced_code_attributes)?,
        ("extension", "inline_code_attributes") => c.options.extension.inline_code_attributes = v.bool(sec, key, d.extension.inline_code_attributes)?,
        ("extension", "link_attributes") => c.options.extension.link_attributes = v.bool(sec, key, d.extension.link_attributes)?,
        ("render", "alert_style") => {
            c.options.render.alert_style =
                match v.one_of(sec, key, &["specific", "semantic"])?.as_deref() {
                    Some("semantic") => comrak::options::AlertStyleType::Semantic,
                    Some(_) => comrak::options::AlertStyleType::Specific,
                    None => d.render.alert_style,
                }
        }
        ("render", "list_style") => {
            c.options.render.list_style =
                match v.one_of(sec, key, &["dash", "plus", "star"])?.as_deref() {
                    Some("plus") => comrak::options::ListStyleType::Plus,
                    Some("star") => comrak::options::ListStyleType::Star,
                    Some(_) => comrak::options::ListStyleType::Dash,
                    None => d.render.list_style,
                }
        }
        _ => {}
    }
    Ok(())
}

type Emit = extern "C" fn(*mut c_void, *const c_char, *const c_char, c_int, *const u8, usize, i64);

fn emit(cb: Emit, ctx: *mut c_void, sec: &str, key: &str, tag: c_int, text: &str, number: i64) {
    let sec = format!("{sec}\0");
    let key = format!("{key}\0");
    cb(
        ctx,
        sec.as_ptr().cast(),
        key.as_ptr().cast(),
        tag,
        text.as_ptr(),
        text.len(),
        number,
    );
}

fn emit_bool(cb: Emit, ctx: *mut c_void, sec: &str, key: &str, value: bool) {
    emit(cb, ctx, sec, key, if value { TAG_TRUE } else { TAG_FALSE }, "", 0);
}

fn emit_usize(cb: Emit, ctx: *mut c_void, sec: &str, key: &str, value: usize) {
    emit(cb, ctx, sec, key, TAG_INTEGER, "", value as i64);
}

fn emit_opt_str(cb: Emit, ctx: *mut c_void, sec: &str, key: &str, value: Option<&str>) {
    match value {
        Some(s) => emit(cb, ctx, sec, key, TAG_STRING, s, 0),
        None => emit(cb, ctx, sec, key, TAG_NIL, "", 0),
    }
}

/// Calls `cb` once for each option with its default: Commonmarker::Config::OPTIONS.
#[no_mangle]
pub extern "C" fn fxcm_defaults(cb: Emit, ctx: *mut c_void) {
    let d = &*DEFAULT_OPTIONS;
    emit_bool(cb, ctx, "parse", "smart", d.parse.smart);
    emit_opt_str(cb, ctx, "parse", "default_info_string", d.parse.default_info_string.as_deref());
    emit_bool(cb, ctx, "parse", "relaxed_tasklist_matching", d.parse.relaxed_tasklist_matching);
    emit_bool(cb, ctx, "parse", "ignore_setext", d.parse.ignore_setext);
    emit_bool(cb, ctx, "parse", "relaxed_autolinks", d.parse.relaxed_autolinks);
    emit_bool(cb, ctx, "parse", "leave_footnote_definitions", d.parse.leave_footnote_definitions);
    emit_bool(cb, ctx, "parse", "sourcepos_chars", d.parse.sourcepos_chars);
    emit_usize(cb, ctx, "parse", "max_nesting_depth", DEFAULT_MAX_NESTING_DEPTH);
    emit_bool(cb, ctx, "parse", "tasklist_in_table", d.parse.tasklist_in_table);
    emit_bool(cb, ctx, "parse", "escaped_char_spans", d.parse.escaped_char_spans);
    emit_bool(cb, ctx, "render", "hardbreaks", d.render.hardbreaks);
    emit_bool(cb, ctx, "render", "github_pre_lang", d.render.github_pre_lang);
    emit_bool(cb, ctx, "render", "full_info_string", d.render.full_info_string);
    emit_usize(cb, ctx, "render", "width", d.render.width);
    emit_bool(cb, ctx, "render", "unsafe", d.render.r#unsafe);
    emit_bool(cb, ctx, "render", "escape", d.render.escape);
    emit_bool(cb, ctx, "render", "sourcepos", d.render.sourcepos);
    emit_bool(cb, ctx, "render", "escaped_char_spans", d.render.escaped_char_spans);
    emit_bool(cb, ctx, "render", "ignore_empty_links", d.render.ignore_empty_links);
    emit_bool(cb, ctx, "render", "gfm_quirks", d.render.gfm_quirks);
    emit_bool(cb, ctx, "render", "prefer_fenced", d.render.prefer_fenced);
    emit_bool(cb, ctx, "render", "tasklist_classes", d.render.tasklist_classes);
    emit_bool(cb, ctx, "render", "compact_html", d.render.compact_html);
    emit(cb, ctx, "render", "alert_style", TAG_SYMBOL, match d.render.alert_style {
        comrak::options::AlertStyleType::Semantic => "semantic",
        _ => "specific",
    }, 0);
    emit(cb, ctx, "render", "list_style", TAG_SYMBOL, match d.render.list_style {
        comrak::options::ListStyleType::Plus => "plus",
        comrak::options::ListStyleType::Star => "star",
        _ => "dash",
    }, 0);
    emit_bool(cb, ctx, "render", "figure_with_caption", d.render.figure_with_caption);
    emit_usize(cb, ctx, "render", "ol_width", d.render.ol_width);
    emit_bool(cb, ctx, "render", "experimental_minimize_commonmark", d.render.experimental_minimize_commonmark);
    emit_bool(cb, ctx, "render", "attributes", d.render.attributes);
    emit_bool(cb, ctx, "extension", "strikethrough", d.extension.strikethrough);
    emit_bool(cb, ctx, "extension", "table", d.extension.table);
    emit_bool(cb, ctx, "extension", "autolink", d.extension.autolink);
    emit_bool(cb, ctx, "extension", "tasklist", d.extension.tasklist);
    emit_bool(cb, ctx, "extension", "superscript", d.extension.superscript);
    emit_opt_str(cb, ctx, "extension", "header_ids", d.extension.header_id_prefix.as_deref());
    emit_bool(cb, ctx, "extension", "header_id_prefix_in_href", d.extension.header_id_prefix_in_href);
    emit_bool(cb, ctx, "extension", "footnotes", d.extension.footnotes);
    emit_bool(cb, ctx, "extension", "inline_footnotes", d.extension.inline_footnotes);
    emit_bool(cb, ctx, "extension", "description_lists", d.extension.description_lists);
    emit_opt_str(cb, ctx, "extension", "front_matter_delimiter", d.extension.front_matter_delimiter.as_deref());
    emit_bool(cb, ctx, "extension", "multiline_block_quotes", d.extension.multiline_block_quotes);
    emit_bool(cb, ctx, "extension", "math_dollars", d.extension.math_dollars);
    emit_bool(cb, ctx, "extension", "math_code", d.extension.math_code);
    emit_bool(cb, ctx, "extension", "math_latex", d.extension.math_latex);
    emit_bool(cb, ctx, "extension", "shortcodes", d.extension.shortcodes);
    emit_bool(cb, ctx, "extension", "wikilinks_title_after_pipe", d.extension.wikilinks_title_after_pipe);
    emit_bool(cb, ctx, "extension", "wikilinks_title_before_pipe", d.extension.wikilinks_title_before_pipe);
    emit_bool(cb, ctx, "extension", "underline", d.extension.underline);
    emit_bool(cb, ctx, "extension", "spoiler", d.extension.spoiler);
    emit_bool(cb, ctx, "extension", "greentext", d.extension.greentext);
    emit_bool(cb, ctx, "extension", "subscript", d.extension.subscript);
    emit_bool(cb, ctx, "extension", "subtext", d.extension.subtext);
    emit_bool(cb, ctx, "extension", "alerts", d.extension.alerts);
    emit_bool(cb, ctx, "extension", "cjk_friendly_emphasis", d.extension.cjk_friendly_emphasis);
    emit_bool(cb, ctx, "extension", "highlight", d.extension.highlight);
    emit_bool(cb, ctx, "extension", "insert", d.extension.insert);
    emit_bool(cb, ctx, "extension", "block_directive", d.extension.block_directive);
    emit_bool(cb, ctx, "extension", "math_dollars_block", d.extension.math_dollars_block);
    emit_bool(cb, ctx, "extension", "wikilinks_ignore_embeds", d.extension.wikilinks_ignore_embeds);
    emit_bool(cb, ctx, "extension", "ofm_callouts", d.extension.ofm_callouts);
    emit_bool(cb, ctx, "extension", "ofm_comments", d.extension.ofm_comments);
    emit_bool(cb, ctx, "extension", "ofm_block_ids", d.extension.ofm_block_ids);
    emit_bool(cb, ctx, "extension", "header_attributes", d.extension.header_attributes);
    emit_bool(cb, ctx, "extension", "fenced_code_attributes", d.extension.fenced_code_attributes);
    emit_bool(cb, ctx, "extension", "inline_code_attributes", d.extension.inline_code_attributes);
    emit_bool(cb, ctx, "extension", "link_attributes", d.extension.link_attributes);
}

/// Hands a text to C: a pointer and a length, given back to fxcm_text_free.
fn give(text: String, out: *mut *mut u8, out_len: *mut usize) {
    let boxed = text.into_bytes().into_boxed_slice();
    unsafe {
        *out_len = boxed.len();
        *out = Box::into_raw(boxed).cast();
    }
}

#[no_mangle]
pub extern "C" fn fxcm_text_free(text: *mut u8, len: usize) {
    if !text.is_null() {
        unsafe { drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(text, len))) };
    }
}

#[no_mangle]
pub extern "C" fn fxcm_new() -> *mut Config {
    Box::into_raw(Box::new(Config {
        options: DEFAULT_OPTIONS.clone(),
        max_nesting_depth: DEFAULT_MAX_NESTING_DEPTH,
        syntax_highlighter: None,
    }))
}

#[no_mangle]
pub extern "C" fn fxcm_free(config: *mut Config) {
    if !config.is_null() {
        unsafe { drop(Box::from_raw(config)) };
    }
}

unsafe fn text_of<'a>(text: *const u8, len: usize) -> &'a str {
    if text.is_null() || len == 0 {
        return "";
    }
    std::str::from_utf8(std::slice::from_raw_parts(text, len)).unwrap_or("")
}

/// Sets one option. Answers 0, or 1 with the error text in `out`.
#[no_mangle]
pub extern "C" fn fxcm_set(
    config: *mut Config,
    sec: *const c_char,
    key: *const c_char,
    tag: c_int,
    text: *const u8,
    len: usize,
    number: i64,
    out: *mut *mut u8,
    out_len: *mut usize,
) -> c_int {
    let config = unsafe { &mut *config };
    let sec = unsafe { CStr::from_ptr(sec) }.to_str().unwrap_or("");
    let key = unsafe { CStr::from_ptr(key) }.to_str().unwrap_or("");
    let value = Val {
        tag,
        text: unsafe { text_of(text, len) },
        number,
    };
    match set_option(config, sec, key, &value) {
        Ok(()) => 0,
        Err(e) => {
            give(e, out, out_len);
            1
        }
    }
}

type AdapterCache = Mutex<HashMap<(String, PathBuf), Arc<SyntectAdapter>>>;

fn adapter_cache() -> &'static AdapterCache {
    static CACHE: OnceLock<AdapterCache> = OnceLock::new();
    CACHE.get_or_init(|| Mutex::new(HashMap::new()))
}

fn build_adapter(theme: &str, path: &Path) -> Result<SyntectAdapter, Failure> {
    if theme.is_empty() {
        return Ok(SyntectAdapter::new(None));
    }
    if path.as_os_str().is_empty() {
        ThemeSet::load_defaults()
            .themes
            .get(theme)
            .ok_or_else(|| fail(ERR_ARG, format!("theme `{theme}` does not exist")))?;
        return Ok(SyntectAdapter::new(Some(theme)));
    }
    if !path.is_dir() {
        return Err(fail(ERR_ARG, "`path` needs to be a directory".to_string()));
    }
    let mut ts = ThemeSet::load_defaults();
    ts.add_from_folder(path)
        .map_err(|e| fail(ERR_ARG, format!("failed to load theme set from path: {e}")))?;
    ts.themes
        .get(theme)
        .ok_or_else(|| fail(ERR_ARG, format!("theme `{theme}` does not exist")))?;
    Ok(SyntectAdapterBuilder::new()
        .theme_set(ts)
        .theme(theme)
        .build())
}

/// Turns the syntax highlighter on, with a theme and a directory of themes
/// (both may be empty). Answers 0, or 1 with the error text in `out`.
#[no_mangle]
pub extern "C" fn fxcm_highlighter(
    config: *mut Config,
    theme: *const u8,
    theme_len: usize,
    path: *const u8,
    path_len: usize,
    out: *mut *mut u8,
    out_len: *mut usize,
) -> c_int {
    let config = unsafe { &mut *config };
    let theme = unsafe { text_of(theme, theme_len) }.to_string();
    let path = PathBuf::from(unsafe { text_of(path, path_len) });
    let path = if path.as_os_str().is_empty() || !path.exists() {
        PathBuf::new()
    } else {
        path.canonicalize().unwrap_or(path)
    };
    let key = (theme, path);
    let mut cache = adapter_cache()
        .lock()
        .unwrap_or_else(PoisonError::into_inner);
    if let Some(adapter) = cache.get(&key) {
        config.syntax_highlighter = Some(Arc::clone(adapter));
        return 0;
    }
    match catch_unwind(|| build_adapter(&key.0, &key.1)) {
        Ok(Ok(adapter)) => {
            let adapter = Arc::new(adapter);
            cache.insert(key, Arc::clone(&adapter));
            config.syntax_highlighter = Some(adapter);
            0
        }
        Ok(Err(e)) => {
            give(e, out, out_len);
            1
        }
        Err(_) => {
            give(
                fail(ERR_RUNTIME, "the syntax highlighter failed to load".to_string()),
                out,
                out_len,
            );
            1
        }
    }
}

struct DepthState {
    depth: usize,
    max_depth: usize,
    exceeded: bool,
}

fn format_node_with_depth_check(
    context: &mut Context<DepthState>,
    node: Node<'_>,
    entering: bool,
) -> Result<ChildRendering, fmt::Error> {
    if entering {
        if context.user.depth > context.user.max_depth {
            context.user.exceeded = true;
        }
        context.user.depth += 1;
    } else {
        context.user.depth -= 1;
    }
    html::format_node_default(context, node, entering)
}

fn nesting_error(max: usize) -> Failure {
    fail(
        ERR_NESTING,
        format!("nesting depth exceeds the max_nesting_depth parse option ({max})"),
    )
}

fn source(text: *const u8, len: usize) -> Result<&'static str, Failure> {
    let bytes: &[u8] = if text.is_null() || len == 0 {
        &[]
    } else {
        unsafe { std::slice::from_raw_parts(text, len) }
    };
    std::str::from_utf8(bytes).map_err(|e| fail(ERR_ENCODING, format!("invalid UTF-8: {e}")))
}

fn to_html(config: &Config, text: &str) -> Result<String, Failure> {
    let arena = Arena::new();
    let root = parse_document(&arena, text, &config.options);
    let mut buffer = String::with_capacity(text.len() * 2);
    let state = html::format_document_with_formatter(
        root,
        &config.options,
        &mut buffer,
        &config.plugins(),
        format_node_with_depth_check,
        DepthState {
            depth: 0,
            max_depth: config.max_nesting_depth,
            exceeded: false,
        },
    )
    .map_err(|e| fail(ERR_RUNTIME, e.to_string()))?;
    if state.exceeded {
        return Err(nesting_error(config.max_nesting_depth));
    }
    Ok(buffer)
}

fn to_commonmark(config: &Config, text: &str) -> Result<String, Failure> {
    let arena = Arena::new();
    let root = parse_document(&arena, text, &config.options);
    let mut depth: usize = 0;
    for edge in root.traverse() {
        match edge {
            comrak::arena_tree::NodeEdge::Start(_) => {
                if depth > config.max_nesting_depth {
                    return Err(nesting_error(config.max_nesting_depth));
                }
                depth += 1;
            }
            comrak::arena_tree::NodeEdge::End(_) => depth -= 1,
        }
    }
    let mut buffer = String::with_capacity(text.len());
    comrak::format_commonmark_with_plugins(root, &config.options, &mut buffer, &config.plugins())
        .map_err(|e| fail(ERR_RUNTIME, e.to_string()))?;
    Ok(buffer)
}

fn render(
    config: *const Config,
    text: *const u8,
    len: usize,
    out: *mut *mut u8,
    out_len: *mut usize,
    how: fn(&Config, &str) -> Result<String, Failure>,
) -> c_int {
    let config = unsafe { &*config };
    let result = catch_unwind(AssertUnwindSafe(|| {
        source(text, len).and_then(|text| how(config, text))
    }));
    match result {
        Ok(Ok(text)) => {
            give(text, out, out_len);
            0
        }
        Ok(Err(e)) => {
            give(e, out, out_len);
            1
        }
        Err(_) => {
            give(
                fail(ERR_RUNTIME, "comrak failed on this text".to_string()),
                out,
                out_len,
            );
            1
        }
    }
}

/// Renders CommonMark as HTML. Answers 0 with the HTML in `out`, or 1 with
/// the error text there.
#[no_mangle]
pub extern "C" fn fxcm_to_html(
    config: *const Config,
    text: *const u8,
    len: usize,
    out: *mut *mut u8,
    out_len: *mut usize,
) -> c_int {
    render(config, text, len, out, out_len, to_html)
}

/// Parses CommonMark and writes it back out as CommonMark.
#[no_mangle]
pub extern "C" fn fxcm_to_commonmark(
    config: *const Config,
    text: *const u8,
    len: usize,
    out: *mut *mut u8,
    out_len: *mut usize,
) -> c_int {
    render(config, text, len, out, out_len, to_commonmark)
}
