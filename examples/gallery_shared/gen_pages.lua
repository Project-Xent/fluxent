local dir = os.scriptdir()

local function slurp(name)
  return io.readfile(path.join(dir, name))
end

local function region(text, start_pat)
  local from = text:find(start_pat)
  assert(from, start_pat)
  local to = text:find("\n};", from, true)
  return text:sub(from, to)
end

local function str(v)
  if v == "NULL" then return nil end
  return v:match('^"(.*)"$')
end

local function load()
  local header, source = slurp("gallery_model.h"), slurp("gallery_model.c")
  local enum = header:match("enum%s*{%s*(PAGE_HOME.-PAGE_COUNT),")
  local pages, index = {}, {}
  for id in enum:gmatch("(PAGE_[%w_]+)") do
    if id ~= "PAGE_COUNT" then
      pages[#pages + 1] = {id = id, name = id == "PAGE_SEP_1" and "sep" or id:sub(6):lower()}
      index[id] = pages[#pages]
    end
  end
  for id, kind, icon, label in region(source, "kNavItems"):gmatch("%[(PAGE_[%w_]+)%]%s*=%s*{XTK_NAV_(%w+),%s*(%S+),%s*(.-)%s*}") do
    local p = assert(index[id], id)
    p.kind, p.icon, p.label = kind:lower(), str(icon:gsub(",$", "")), str(label)
  end
  for id, text in region(source, "kCategoryBlurbs"):gmatch('%[(PAGE_[%w_]+)%]%s*=%s*"(.-)"') do
    assert(index[id], id).blurb = text
  end
  local aliases = {}
  for id, label in region(source, "search_aliases %[%]"):gmatch('{(PAGE_[%w_]+),%s*"(.-)"%s*}') do
    aliases[#aliases + 1] = {page = assert(index[id], id).name, label = label}
  end
  for _, p in ipairs(pages) do assert(p.kind, p.id) end
  return pages, aliases
end

local function quote(s)
  if not s then return nil end
  local esc = s:gsub('\\', '\\\\'):gsub('"', '\\"')
  return '"' .. esc .. '"'
end

local function zig(pages, aliases)
  local out = {"const zx = @import(\"zxent\");", "", "pub const Page = enum(i32) {"}
  for _, p in ipairs(pages) do out[#out + 1] = "    " .. p.name .. "," end
  out[#out + 1] = "};"
  out[#out + 1] = ""
  out[#out + 1] = "pub const Entry = struct {\n    page: Page,\n    kind: zx.NavKind,\n    icon: ?[]const u8 = null,\n    label: ?[]const u8 = null,\n    blurb: []const u8 = \"\",\n};"
  out[#out + 1] = ""
  out[#out + 1] = "pub const entries = [_]Entry{"
  for _, p in ipairs(pages) do
    local f = {".page = ." .. p.name, ".kind = ." .. p.kind}
    if p.icon then f[#f + 1] = ".icon = " .. quote(p.icon) end
    if p.label then f[#f + 1] = ".label = " .. quote(p.label) end
    if p.blurb then f[#f + 1] = ".blurb = " .. quote(p.blurb) end
    out[#out + 1] = "    .{ " .. table.concat(f, ", ") .. " },"
  end
  out[#out + 1] = "};"
  out[#out + 1] = ""
  out[#out + 1] = "pub const aliases = [_]struct { page: Page, label: []const u8 }{"
  for _, a in ipairs(aliases) do out[#out + 1] = "    .{ .page = ." .. a.page .. ", .label = " .. quote(a.label) .. " }," end
  out[#out + 1] = "};"
  return table.concat(out, "\n") .. "\n"
end

local function camel(name)
  return (name:gsub("^%l", string.upper):gsub("_(%l)", function(c) return c:upper() end))
end

local function opt(v, none, some)
  return v and some:format(quote(v)) or none
end

local function python(pages, aliases)
  local out = {
    "from typing import NamedTuple",
    "from enum import IntEnum",
    "",
    "from xenthon import NavKind",
    "",
    "",
    "class Page(IntEnum):",
  }
  for i, p in ipairs(pages) do out[#out + 1] = ("    %s = %d"):format(p.name, i - 1) end
  out[#out + 1] = "\n\nclass Entry(NamedTuple):\n    page: Page\n    kind: NavKind\n    icon: str | None\n    label: str | None\n    blurb: str\n\n"
  out[#out + 1] = "ENTRIES = ("
  for _, p in ipairs(pages) do
    out[#out + 1] = ("    Entry(Page.%s, NavKind.%s, %s, %s, %s),"):format(p.name, p.kind:upper(), quote(p.icon) or "None", quote(p.label) or "None", quote(p.blurb or ""))
  end
  out[#out + 1] = ")\n\nALIASES = ("
  for _, a in ipairs(aliases) do out[#out + 1] = ("    (Page.%s, %s),"):format(a.page, quote(a.label)) end
  out[#out + 1] = ")"
  return table.concat(out, "\n") .. "\n"
end

local function rust(pages, aliases)
  local out = {
    "use oxent::NavKind;",
    "",
    "#[derive(Clone, Copy, PartialEq, Eq, Debug)]",
    "#[repr(i32)]",
    "pub enum Page {",
  }
  for _, p in ipairs(pages) do out[#out + 1] = "    " .. camel(p.name) .. "," end
  out[#out + 1] = "}\n\npub struct Entry {\n    pub page: Page,\n    pub kind: NavKind,\n    pub icon: Option<&'static str>,\n    pub label: Option<&'static str>,\n    pub blurb: &'static str,\n}\n"
  out[#out + 1] = ("pub const ENTRIES: [Entry; %d] = ["):format(#pages)
  for _, p in ipairs(pages) do
    out[#out + 1] = ("    Entry { page: Page::%s, kind: NavKind::%s, icon: %s, label: %s, blurb: %s },"):format(
      camel(p.name), camel(p.kind), opt(p.icon, "None", "Some(%s)"), opt(p.label, "None", "Some(%s)"), quote(p.blurb or ""))
  end
  out[#out + 1] = ("];\n\npub const ALIASES: [(Page, &str); %d] = ["):format(#aliases)
  for _, a in ipairs(aliases) do out[#out + 1] = ("    (Page::%s, %s),"):format(camel(a.page), quote(a.label)) end
  out[#out + 1] = "];"
  return table.concat(out, "\n") .. "\n"
end

local function haskell(pages, aliases)
  local out = {
    "{-# LANGUAGE OverloadedStrings #-}",
    "module GalleryPages (Page (..), Entry (..), entries, aliases) where",
    "",
    "import Data.Text (Text)",
    "import Xent (NavKind (..))",
    "",
    "data Page",
  }
  for i, p in ipairs(pages) do out[#out + 1] = (i == 1 and "  = Page%s" or "  | Page%s"):format(camel(p.name)) end
  out[#out + 1] = "  deriving (Eq, Ord, Show, Enum, Bounded)\n\ndata Entry = Entry\n  { entryPage :: Page\n  , entryKind :: NavKind\n  , entryIcon :: Maybe Text\n  , entryLabel :: Maybe Text\n  , entryBlurb :: Text\n  }\n\nentries :: [Entry]\nentries ="
  for i, p in ipairs(pages) do
    out[#out + 1] = ("  %s Entry Page%s NavKind%s %s %s %s"):format(i == 1 and "[" or ",", camel(p.name), camel(p.kind),
      opt(p.icon, "Nothing", "(Just %s)"), opt(p.label, "Nothing", "(Just %s)"), quote(p.blurb or ""))
  end
  out[#out + 1] = "  ]\n\naliases :: [(Page, Text)]\naliases ="
  for i, a in ipairs(aliases) do out[#out + 1] = ("  %s (Page%s, %s)"):format(i == 1 and "[" or ",", camel(a.page), quote(a.label)) end
  out[#out + 1] = "  ]"
  return table.concat(out, "\n") .. "\n"
end

local function go(pages, aliases)
  local out = {
    "package common",
    "",
    "import \"github.com/Project-Xent/xent-go\"",
    "",
    "type Page int",
    "",
    "const (",
  }
  for i, p in ipairs(pages) do
    local line = "\tPage" .. camel(p.name)
    if i == 1 then line = line .. " Page = iota" end
    out[#out + 1] = line
  end
  out[#out + 1] = ")"
  out[#out + 1] = ""
  out[#out + 1] = "type Entry struct {\n\tPage  Page\n\tKind  xent.NavKind\n\tIcon  string\n\tLabel string\n\tBlurb string\n}"
  out[#out + 1] = ""
  out[#out + 1] = "var Entries = []Entry{"
  for _, p in ipairs(pages) do
    out[#out + 1] = string.format(
      "\t{Page: Page%s, Kind: xent.NavKind%s, Icon: %s, Label: %s, Blurb: %s},",
      camel(p.name), camel(p.kind), quote(p.icon or ""), quote(p.label or ""), quote(p.blurb or "")
    )
  end
  out[#out + 1] = "}"
  out[#out + 1] = ""
  out[#out + 1] = "type Alias struct {\n\tPage  Page\n\tLabel string\n}"
  out[#out + 1] = ""
  out[#out + 1] = "var Aliases = []Alias{"
  for _, a in ipairs(aliases) do
    out[#out + 1] = string.format("\t{Page: Page%s, Label: %s},", camel(a.page), quote(a.label))
  end
  out[#out + 1] = "}"
  return table.concat(out, "\n") .. "\n"
end

local emitters = {zig = zig, python = python, rust = rust, haskell = haskell, go = go}

function main(lang, target)
  local emit = assert(emitters[lang], "usage: xmake l gen_pages.lua <zig|python|rust|haskell|go> <out>")
  local pages, aliases = load()
  io.writefile(target, emit(pages, aliases))
  print(("generated %s gallery pages (%d entries): %s"):format(lang, #pages, target))
end

