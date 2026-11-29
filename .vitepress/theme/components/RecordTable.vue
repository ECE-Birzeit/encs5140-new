<script setup lang="ts">
// A results table students fill in: every empty cell of the markdown table inside it becomes an
// input. Values are kept in this browser (localStorage), so a reload doesn't lose them.
// "Export CSV" downloads the whole table, filled cells included; "Clear" empties this table only
// (after asking), since measurements are harder to redo than checklist ticks.
//
//   <RecordTable id="activity" title="Activity measurements">
//
//   | Measurement | Cycles | µs |
//   | --- | --- | --- |
//   | `lat_min` | | |
//
//   </RecordTable>
import { ref, onMounted } from "vue";
import { useData } from "vitepress";

const props = defineProps<{ id: string; title?: string }>();
const { theme } = useData();
const root = ref<HTMLElement>();
const filled = ref(0);
const total = ref(0);
let inputs: HTMLInputElement[] = [];

const key = () => `record:${location.pathname}:${props.id}`;

function save() {
  try {
    localStorage.setItem(key(), JSON.stringify(inputs.map((i) => i.value)));
  } catch {}
}

function count() {
  filled.value = inputs.filter((i) => i.value.trim() !== "").length;
}

function clear() {
  if (!inputs.some((i) => i.value) || !confirm("Clear every value in this table?")) return;
  inputs.forEach((i) => (i.value = ""));
  try {
    localStorage.removeItem(key());
  } catch {}
  count();
}

// The table as CSV: header row first, then each row, with the student's values in place.
function exportCsv() {
  const table = root.value!.querySelector("table");
  if (!table) return;
  const quote = (s: string) => (/[",\n]/.test(s) ? `"${s.replace(/"/g, '""')}"` : s);
  const lines = Array.from(table.rows).map((row) =>
    Array.from(row.cells)
      .map((cell) => {
        const input = cell.querySelector("input");
        return quote((input ? input.value : cell.textContent || "").trim());
      })
      .join(","),
  );
  const page = location.pathname.split("/").filter(Boolean).pop() || "page";
  const name = `${theme.value.lab?.code || "lab"}-${page}-${props.id}.csv`;
  // The byte-order mark makes Excel read µ, °, and other symbols correctly
  const blob = new Blob(["﻿" + lines.join("\r\n") + "\r\n"], { type: "text/csv;charset=utf-8" });
  const link = document.createElement("a");
  link.href = URL.createObjectURL(blob);
  link.download = name;
  link.click();
  URL.revokeObjectURL(link.href);
}

onMounted(() => {
  let saved: string[] = [];
  try {
    saved = JSON.parse(localStorage.getItem(key()) || "[]");
  } catch {}
  const cells = root.value!.querySelectorAll<HTMLTableCellElement>("tbody td");
  cells.forEach((cell) => {
    if (cell.textContent!.trim() !== "") return; // A given value or a label: leave it
    const header = cell.closest("table")!.rows[0]?.cells[cell.cellIndex]?.textContent?.trim();
    const label = cell.parentElement!.cells[0]?.textContent?.trim();
    const input = document.createElement("input");
    input.type = "text";
    input.spellcheck = false;
    input.autocomplete = "off";
    input.setAttribute("aria-label", [label, header].filter(Boolean).join(", "));
    input.value = saved[inputs.length] ?? "";
    input.addEventListener("input", () => {
      save();
      count();
    });
    cell.classList.add("record-cell");
    cell.append(input);
    inputs.push(input);
  });
  total.value = inputs.length;
  count();
});
</script>

<template>
  <div ref="root" class="record-table" :class="{ complete: total && filled === total }">
    <div class="record-head">
      <span class="record-title">{{ title || "Record" }}</span>
      <span class="record-count">{{ filled }} / {{ total }}</span>
      <button type="button" class="record-btn" title="Download this table as a CSV file" @click="exportCsv">
        Export CSV
      </button>
      <button type="button" class="record-btn" title="Empty this table" @click="clear">Clear</button>
    </div>
    <div class="record-body"><slot /></div>
  </div>
</template>

<style>
.record-table {
  margin: 24px 0;
  border: 1px solid var(--vp-c-divider);
  border-left: 4px solid var(--vp-c-brand-1);
  border-radius: 8px;
  background: var(--vp-c-bg-soft);
}
.record-table.complete {
  border-left-color: var(--vp-c-green-1);
}
.record-head {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 8px 12px;
  padding: 10px 16px;
  border-bottom: 1px solid var(--vp-c-divider);
}
.record-title {
  font-weight: 600;
}
.record-count {
  color: var(--vp-c-text-2);
  font-size: 14px;
  font-variant-numeric: tabular-nums;
}
.record-btn {
  padding: 2px 12px;
  border: 1px solid var(--vp-c-divider);
  border-radius: 6px;
  font-size: 13px;
  color: var(--vp-c-text-2);
  background: var(--vp-c-bg);
}
.record-btn:first-of-type {
  margin-left: auto;
}
.record-btn:hover {
  color: var(--vp-c-text-1);
  border-color: var(--vp-c-brand-1);
}
.vp-doc .record-body table {
  margin: 0;
  border: none;
}
.vp-doc .record-body td.record-cell {
  padding: 4px 8px;
  min-width: 96px;
}
.record-body input {
  width: 100%;
  padding: 4px 8px;
  border: 1px solid var(--vp-c-divider);
  border-radius: 4px;
  font: inherit;
  font-variant-numeric: tabular-nums;
  color: var(--vp-c-text-1);
  background: var(--vp-c-bg);
}
.record-body input:focus {
  outline: none;
  border-color: var(--vp-c-brand-1);
}
</style>
