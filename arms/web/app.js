(() => {
  "use strict";

  const STORAGE_KEY = "bnmit_arms_records_v1";
  const PASS_MARKS = 40;

  const SAMPLE_STUDENTS = [
    {
      id: "1BG24CS014",
      name: "Priya Nair",
      department: "Computer Science & Engineering",
      course: "Data Structures & Algorithms",
      attendance: 95.5,
      marks: 92.0,
      grade: "A",
    },
    {
      id: "1BG24ME029",
      name: "Aarav Sharma",
      department: "Mechanical Engineering",
      course: "Engineering Thermodynamics",
      attendance: 89.0,
      marks: 84.5,
      grade: "B",
    },
    {
      id: "1BG24IS042",
      name: "Sneha Kulkarni",
      department: "Information Science & Engineering",
      course: "Database Management Systems",
      attendance: 91.5,
      marks: 88.0,
      grade: "A",
    },
    {
      id: "1BG24EC018",
      name: "Rohan Verma",
      department: "Electronics & Communication",
      course: "Digital Signal Processing",
      attendance: 76.0,
      marks: 63.5,
      grade: "C",
    },
    {
      id: "1BG24AI005",
      name: "Vikram Rao",
      department: "Artificial Intelligence & ML",
      course: "Machine Learning Foundations",
      attendance: 68.5,
      marks: 37.0,
      grade: "F",
    },
  ];

  let students = [];
  let sortState = { key: "id", dir: "asc" };
  let lastReportText = "";
  let lastReportFilename = "bnmit-report.txt";
  let toastTimer = null;

  /* ---------- Utilities ---------- */

  function computeGrade(marks) {
    if (marks >= 85) return "A";
    if (marks >= 70) return "B";
    if (marks >= 55) return "C";
    if (marks >= 40) return "D";
    return "F";
  }

  function escapeHtml(value) {
    return String(value)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#39;");
  }

  function normalizeId(value) {
    return value.trim().toUpperCase();
  }

  function showToast(message) {
    const toast = document.getElementById("toast");
    toast.textContent = message;
    toast.classList.add("show");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => toast.classList.remove("show"), 2600);
  }

  function loadFromStorage() {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw === null) {
      students = SAMPLE_STUDENTS.map((s) => ({ ...s }));
      saveToStorage();
      return;
    }
    try {
      const parsed = JSON.parse(raw);
      if (Array.isArray(parsed)) {
        students = parsed.map((s) => ({
          ...s,
          id: normalizeId(s.id || ""),
          attendance: Number(s.attendance),
          marks: Number(s.marks),
          grade: computeGrade(Number(s.marks)),
        }));
      } else {
        students = [];
      }
    } catch {
      students = [];
    }
  }

  function saveToStorage() {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(students));
  }

  /* ---------- Navigation ---------- */

  function switchTab(tabName) {
    document.querySelectorAll(".nav-tab").forEach((btn) => {
      const active = btn.dataset.tab === tabName;
      btn.classList.toggle("active", active);
      btn.setAttribute("aria-selected", String(active));
    });

    document.querySelectorAll(".tab-panel").forEach((panel) => {
      const active = panel.id === `tab-${tabName}`;
      panel.classList.toggle("active", active);
      panel.hidden = !active;
    });

    if (tabName === "reports") {
      populateReportStudentSelect();
      renderReport();
    }
  }

  /* ---------- Dashboard ---------- */

  function renderDashboard() {
    const total = students.length;
    const totalEl = document.getElementById("kpi-total");
    const passRateEl = document.getElementById("kpi-pass-rate");
    const attEl = document.getElementById("kpi-attendance");
    const marksEl = document.getElementById("kpi-marks");
    const topNameEl = document.getElementById("kpi-top-name");
    const topDetailEl = document.getElementById("kpi-top-detail");

    totalEl.textContent = String(total);

    if (total === 0) {
      passRateEl.textContent = "0% pass rate";
      attEl.textContent = "0.0%";
      marksEl.textContent = "0.0";
      topNameEl.textContent = "—";
      topDetailEl.textContent = "No records available";
    } else {
      const sumAtt = students.reduce((acc, s) => acc + s.attendance, 0);
      const sumMarks = students.reduce((acc, s) => acc + s.marks, 0);
      const passed = students.filter((s) => s.marks >= PASS_MARKS).length;
      const top = students.reduce((best, cur) => (cur.marks > best.marks ? cur : best), students[0]);

      passRateEl.textContent = `${((passed / total) * 100).toFixed(1)}% pass rate (${passed}/${total})`;
      attEl.textContent = `${(sumAtt / total).toFixed(1)}%`;
      marksEl.textContent = (sumMarks / total).toFixed(1);
      topNameEl.textContent = top.name;
      topDetailEl.textContent = `${top.id} • ${top.marks.toFixed(1)} marks (Grade ${top.grade})`;
    }

    renderGradeBars();
    renderRecentTable();
  }

  function renderGradeBars() {
    const container = document.getElementById("grade-bars");
    const grades = ["A", "B", "C", "D", "F"];
    const total = students.length || 1;

    container.innerHTML = grades
      .map((g) => {
        const count = students.filter((s) => s.grade === g).length;
        const pct = Math.round((count / total) * 100);
        return `
          <div class="grade-bar-row">
            <span class="grade-pill grade-${g}">${g}</span>
            <div class="grade-bar-track">
              <div class="grade-bar-fill grade-${g}" style="width: ${students.length ? pct : 0}%"></div>
            </div>
            <span class="grade-bar-count">${count}</span>
          </div>
        `;
      })
      .join("");
  }

  function renderRecentTable() {
    const tbody = document.getElementById("dashboard-recent-body");
    if (students.length === 0) {
      tbody.innerHTML = `<tr><td colspan="5" class="empty-cell">No student records yet.</td></tr>`;
      return;
    }

    const recent = [...students].slice(-5).reverse();
    tbody.innerHTML = recent
      .map(
        (s) => `
        <tr>
          <td><strong>${escapeHtml(s.id)}</strong></td>
          <td>${escapeHtml(s.name)}</td>
          <td>${escapeHtml(s.department)}</td>
          <td>${s.marks.toFixed(1)}</td>
          <td><span class="grade-pill grade-${s.grade}">${s.grade}</span></td>
        </tr>
      `
      )
      .join("");
  }

  /* ---------- Registration ---------- */

  function updateGradePreview(marksInput, previewEl) {
    const val = marksInput.value.trim();
    if (val === "") {
      previewEl.textContent = "—";
      previewEl.className = "grade-pill grade-muted";
      return;
    }
    const num = Number(val);
    if (Number.isNaN(num) || num < 0 || num > 100) {
      previewEl.textContent = "Invalid";
      previewEl.className = "grade-pill grade-muted";
      return;
    }
    const g = computeGrade(num);
    previewEl.textContent = g;
    previewEl.className = `grade-pill grade-${g}`;
  }

  function handleRegisterSubmit(event) {
    event.preventDefault();
    const errorEl = document.getElementById("reg-error");
    errorEl.textContent = "";

    const id = normalizeId(document.getElementById("reg-id").value);
    const name = document.getElementById("reg-name").value.trim();
    const department = document.getElementById("reg-dept").value.trim();
    const course = document.getElementById("reg-course").value.trim();
    const attRaw = document.getElementById("reg-attendance").value.trim();
    const marksRaw = document.getElementById("reg-marks").value.trim();

    if (!id || !name || !department || !course || attRaw === "" || marksRaw === "") {
      errorEl.textContent = "Please fill in all required fields.";
      return;
    }

    if (students.some((s) => s.id === id)) {
      errorEl.textContent = `Student ID "${id}" already exists.`;
      return;
    }

    const attendance = Number(attRaw);
    const marks = Number(marksRaw);
    if (Number.isNaN(attendance) || attendance < 0 || attendance > 100) {
      errorEl.textContent = "Attendance % must be between 0 and 100.";
      return;
    }
    if (Number.isNaN(marks) || marks < 0 || marks > 100) {
      errorEl.textContent = "Marks must be between 0 and 100.";
      return;
    }

    const grade = computeGrade(marks);
    students.push({ id, name, department, course, attendance, marks, grade });
    saveToStorage();
    refreshAll();

    event.target.reset();
    updateGradePreview(document.getElementById("reg-marks"), document.getElementById("reg-grade-preview"));
    showToast(`Registered ${id} (${name}) — Grade ${grade}`);
  }

  /* ---------- Manage Records (Search, Sort, Edit, Delete) ---------- */

  function getFilteredAndSorted() {
    const query = document.getElementById("search-input").value.trim().toLowerCase();
    const filtered = query
      ? students.filter(
          (s) => s.id.toLowerCase().includes(query) || s.name.toLowerCase().includes(query)
        )
      : [...students];

    const { key, dir } = sortState;
    const factor = dir === "asc" ? 1 : -1;

    filtered.sort((a, b) => {
      if (key === "attendance" || key === "marks") {
        return (a[key] - b[key]) * factor;
      }
      return String(a[key]).localeCompare(String(b[key])) * factor;
    });

    return filtered;
  }

  function renderRecordsTable() {
    const tbody = document.getElementById("records-table-body");
    const countLabel = document.getElementById("record-count-label");
    const rows = getFilteredAndSorted();

    countLabel.textContent = `${rows.length} of ${students.length} record${students.length === 1 ? "" : "s"}`;

    document.querySelectorAll("th.sortable").forEach((th) => {
      const ind = th.querySelector(".sort-ind");
      if (th.dataset.sort === sortState.key) {
        ind.textContent = sortState.dir === "asc" ? "▲" : "▼";
      } else {
        ind.textContent = "";
      }
    });

    if (rows.length === 0) {
      tbody.innerHTML = `<tr><td colspan="8" class="empty-cell">No matching student records found.</td></tr>`;
      return;
    }

    tbody.innerHTML = rows
      .map(
        (s) => `
        <tr>
          <td><strong>${escapeHtml(s.id)}</strong></td>
          <td>${escapeHtml(s.name)}</td>
          <td>${escapeHtml(s.department)}</td>
          <td>${escapeHtml(s.course)}</td>
          <td class="num">${s.attendance.toFixed(1)}%</td>
          <td class="num">${s.marks.toFixed(1)}</td>
          <td class="center"><span class="grade-pill grade-${s.grade}">${s.grade}</span></td>
          <td class="center">
            <div class="row-actions">
              <button class="btn btn-outline btn-sm" type="button" data-action="edit" data-id="${escapeHtml(s.id)}">Edit</button>
              <button class="btn btn-danger-outline btn-sm" type="button" data-action="delete" data-id="${escapeHtml(s.id)}">Delete</button>
            </div>
          </td>
        </tr>
      `
      )
      .join("");
  }

  function openEditModal(studentId) {
    const student = students.find((s) => s.id === studentId);
    if (!student) return;

    document.getElementById("edit-id").value = student.id;
    document.getElementById("edit-name").value = student.name;
    document.getElementById("edit-dept").value = student.department;
    document.getElementById("edit-course").value = student.course;
    document.getElementById("edit-attendance").value = student.attendance;
    document.getElementById("edit-marks").value = student.marks;
    document.getElementById("edit-error").textContent = "";

    updateGradePreview(document.getElementById("edit-marks"), document.getElementById("edit-grade-preview"));
    document.getElementById("edit-modal").hidden = false;
  }

  function closeEditModal() {
    document.getElementById("edit-modal").hidden = true;
  }

  function handleEditSubmit(event) {
    event.preventDefault();
    const errorEl = document.getElementById("edit-error");
    errorEl.textContent = "";

    const id = document.getElementById("edit-id").value;
    const name = document.getElementById("edit-name").value.trim();
    const department = document.getElementById("edit-dept").value.trim();
    const course = document.getElementById("edit-course").value.trim();
    const attendance = Number(document.getElementById("edit-attendance").value);
    const marks = Number(document.getElementById("edit-marks").value);

    if (!name || !department || !course) {
      errorEl.textContent = "Name, Department, and Course are required.";
      return;
    }
    if (Number.isNaN(attendance) || attendance < 0 || attendance > 100) {
      errorEl.textContent = "Attendance % must be between 0 and 100.";
      return;
    }
    if (Number.isNaN(marks) || marks < 0 || marks > 100) {
      errorEl.textContent = "Marks must be between 0 and 100.";
      return;
    }

    const idx = students.findIndex((s) => s.id === id);
    if (idx === -1) return;

    students[idx] = {
      id,
      name,
      department,
      course,
      attendance,
      marks,
      grade: computeGrade(marks),
    };

    saveToStorage();
    closeEditModal();
    refreshAll();
    showToast(`Updated record for ${id}`);
  }

  function deleteStudent(studentId) {
    const student = students.find((s) => s.id === studentId);
    if (!student) return;
    if (!window.confirm(`Delete record for ${student.name} (${student.id})?`)) {
      return;
    }
    students = students.filter((s) => s.id !== studentId);
    saveToStorage();
    refreshAll();
    showToast(`Deleted ${student.id}`);
  }

  /* ---------- Reports ---------- */

  function populateReportStudentSelect() {
    const select = document.getElementById("report-student-select");
    const prev = select.value;

    if (students.length === 0) {
      select.innerHTML = `<option value="">No students available</option>`;
      return;
    }

    select.innerHTML = students
      .map(
        (s) => `<option value="${escapeHtml(s.id)}">${escapeHtml(s.id)} — ${escapeHtml(s.name)}</option>`
      )
      .join("");

    if (students.some((s) => s.id === prev)) {
      select.value = prev;
    }
  }

  function renderReport() {
    const type = document.getElementById("report-type").value;
    const studentWrap = document.getElementById("report-student-wrap");
    const preview = document.getElementById("report-preview");

    studentWrap.style.display = type === "individual" ? "flex" : "none";

    if (students.length === 0) {
      preview.innerHTML = `<p class="empty-cell">No student records available to generate a report.</p>`;
      lastReportText = "";
      return;
    }

    const generatedOn = new Date().toLocaleString();

    if (type === "individual") {
      const selectedId = document.getElementById("report-student-select").value || students[0].id;
      const s = students.find((item) => item.id === selectedId) || students[0];
      const status = s.marks >= PASS_MARKS ? "PASS" : "FAIL";

      preview.innerHTML = `
        <div class="sheet-banner">
          <div>
            <h3>BNM Institute of Technology</h3>
            <p>Official Individual Student Mark Sheet</p>
          </div>
          <span class="badge badge-teal">Generated: ${escapeHtml(generatedOn)}</span>
        </div>

        <div class="sheet-meta-grid">
          <div class="sheet-meta-item"><span>Student ID</span><strong>${escapeHtml(s.id)}</strong></div>
          <div class="sheet-meta-item"><span>Full Name</span><strong>${escapeHtml(s.name)}</strong></div>
          <div class="sheet-meta-item"><span>Department</span><strong>${escapeHtml(s.department)}</strong></div>
          <div class="sheet-meta-item"><span>Course</span><strong>${escapeHtml(s.course)}</strong></div>
        </div>

        <div class="table-wrap">
          <table class="data-table">
            <thead>
              <tr>
                <th>Course</th>
                <th class="num">Attendance %</th>
                <th class="num">Marks Obtained</th>
                <th class="num">Max Marks</th>
                <th class="center">Grade</th>
                <th class="center">Result</th>
              </tr>
            </thead>
            <tbody>
              <tr>
                <td>${escapeHtml(s.course)}</td>
                <td class="num">${s.attendance.toFixed(1)}%</td>
                <td class="num">${s.marks.toFixed(1)}</td>
                <td class="num">100.0</td>
                <td class="center"><span class="grade-pill grade-${s.grade}">${s.grade}</span></td>
                <td class="center"><strong>${status}</strong></td>
              </tr>
            </tbody>
          </table>
        </div>
      `;

      lastReportFilename = `marksheet-${s.id}.txt`;
      lastReportText = [
        "BNM INSTITUTE OF TECHNOLOGY - STUDENT MARK SHEET",
        `Generated: ${generatedOn}`,
        "------------------------------------------------------------",
        `Student ID   : ${s.id}`,
        `Full Name    : ${s.name}`,
        `Department   : ${s.department}`,
        `Course       : ${s.course}`,
        `Attendance   : ${s.attendance.toFixed(1)}%`,
        `Marks        : ${s.marks.toFixed(1)} / 100.0`,
        `Grade        : ${s.grade}`,
        `Result       : ${status}`,
        "------------------------------------------------------------",
      ].join("\n");
    } else {
      const total = students.length;
      const highest = students.reduce((a, b) => (b.marks > a.marks ? b : a), students[0]);
      const lowest = students.reduce((a, b) => (b.marks < a.marks ? b : a), students[0]);
      const avgMarks = students.reduce((sum, s) => sum + s.marks, 0) / total;
      const avgAtt = students.reduce((sum, s) => sum + s.attendance, 0) / total;
      const passed = students.filter((s) => s.marks >= PASS_MARKS).length;
      const failed = total - passed;

      preview.innerHTML = `
        <div class="sheet-banner">
          <div>
            <h3>BNM Institute of Technology</h3>
            <p>Class Academic Performance Summary</p>
          </div>
          <span class="badge badge-teal">Generated: ${escapeHtml(generatedOn)}</span>
        </div>

        <div class="summary-stat-grid">
          <div class="summary-stat"><span>Total Students</span><strong>${total}</strong></div>
          <div class="summary-stat"><span>Class Average</span><strong>${avgMarks.toFixed(2)}</strong></div>
          <div class="summary-stat"><span>Avg Attendance</span><strong>${avgAtt.toFixed(1)}%</strong></div>
          <div class="summary-stat"><span>Highest Marks</span><strong>${highest.marks.toFixed(1)} (${escapeHtml(highest.id)})</strong></div>
          <div class="summary-stat"><span>Pass / Fail</span><strong>${passed} / ${failed}</strong></div>
        </div>

        <div class="table-wrap">
          <table class="data-table">
            <thead>
              <tr>
                <th>Student ID</th>
                <th>Full Name</th>
                <th>Department</th>
                <th>Course</th>
                <th class="num">Attendance %</th>
                <th class="num">Marks</th>
                <th class="center">Grade</th>
              </tr>
            </thead>
            <tbody>
              ${students
                .map(
                  (s) => `
                  <tr>
                    <td><strong>${escapeHtml(s.id)}</strong></td>
                    <td>${escapeHtml(s.name)}</td>
                    <td>${escapeHtml(s.department)}</td>
                    <td>${escapeHtml(s.course)}</td>
                    <td class="num">${s.attendance.toFixed(1)}%</td>
                    <td class="num">${s.marks.toFixed(1)}</td>
                    <td class="center"><span class="grade-pill grade-${s.grade}">${s.grade}</span></td>
                  </tr>
                `
                )
                .join("")}
            </tbody>
          </table>
        </div>
      `;

      lastReportFilename = "bnmit-class-performance-summary.txt";
      const lines = [
        "BNM INSTITUTE OF TECHNOLOGY - CLASS PERFORMANCE SUMMARY",
        `Generated: ${generatedOn}`,
        "==========================================================================================",
        `Total Students : ${total}`,
        `Class Average  : ${avgMarks.toFixed(2)}`,
        `Avg Attendance : ${avgAtt.toFixed(1)}%`,
        `Highest Marks  : ${highest.marks.toFixed(1)} (${highest.id} - ${highest.name})`,
        `Lowest Marks   : ${lowest.marks.toFixed(1)} (${lowest.id} - ${lowest.name})`,
        `Passed / Failed: ${passed} / ${failed}`,
        "------------------------------------------------------------------------------------------",
        "ID           | Name                 | Dept                              | Attend | Marks | Grade",
        "------------------------------------------------------------------------------------------",
        ...students.map(
          (s) =>
            `${s.id.padEnd(12)} | ${s.name.slice(0, 20).padEnd(20)} | ${s.department.slice(0, 33).padEnd(33)} | ${s.attendance.toFixed(1).padStart(5)}% | ${s.marks.toFixed(1).padStart(5)} | ${s.grade}`
        ),
        "==========================================================================================",
      ];
      lastReportText = lines.join("\n");
    }
  }

  function downloadReport() {
    if (!lastReportText) {
      showToast("No report content to download.");
      return;
    }
    const blob = new Blob([lastReportText], { type: "text/plain;charset=utf-8" });
    const url = URL.createObjectURL(blob);
    const link = document.createElement("a");
    link.href = url;
    link.download = lastReportFilename;
    document.body.appendChild(link);
    link.click();
    link.remove();
    URL.revokeObjectURL(url);
    showToast(`Downloaded ${lastReportFilename}`);
  }

  /* ---------- Wiring ---------- */

  function refreshAll() {
    renderDashboard();
    renderRecordsTable();
    populateReportStudentSelect();
    if (!document.getElementById("tab-reports").hidden) {
      renderReport();
    }
  }

  function init() {
    loadFromStorage();

    document.querySelectorAll(".nav-tab").forEach((btn) => {
      btn.addEventListener("click", () => switchTab(btn.dataset.tab));
    });

    document.querySelectorAll("[data-goto]").forEach((btn) => {
      btn.addEventListener("click", () => switchTab(btn.dataset.goto));
    });

    document.getElementById("reset-demo-btn").addEventListener("click", () => {
      if (!window.confirm("Restore the 5 default sample student records?")) return;
      students = SAMPLE_STUDENTS.map((s) => ({ ...s }));
      saveToStorage();
      refreshAll();
      showToast("Sample student records restored.");
    });

    const regMarks = document.getElementById("reg-marks");
    const regPreview = document.getElementById("reg-grade-preview");
    regMarks.addEventListener("input", () => updateGradePreview(regMarks, regPreview));
    document.getElementById("register-form").addEventListener("submit", handleRegisterSubmit);
    document.getElementById("register-form").addEventListener("reset", () => {
      document.getElementById("reg-error").textContent = "";
      setTimeout(() => updateGradePreview(regMarks, regPreview), 0);
    });

    document.getElementById("search-input").addEventListener("input", renderRecordsTable);

    document.querySelectorAll("th.sortable").forEach((th) => {
      th.addEventListener("click", () => {
        const key = th.dataset.sort;
        if (sortState.key === key) {
          sortState.dir = sortState.dir === "asc" ? "desc" : "asc";
        } else {
          sortState = { key, dir: "asc" };
        }
        renderRecordsTable();
      });
    });

    document.getElementById("records-table-body").addEventListener("click", (event) => {
      const btn = event.target.closest("button[data-action]");
      if (!btn) return;
      const { action, id } = btn.dataset;
      if (action === "edit") openEditModal(id);
      if (action === "delete") deleteStudent(id);
    });

    const editMarks = document.getElementById("edit-marks");
    const editPreview = document.getElementById("edit-grade-preview");
    editMarks.addEventListener("input", () => updateGradePreview(editMarks, editPreview));
    document.getElementById("edit-form").addEventListener("submit", handleEditSubmit);
    document.getElementById("edit-close-btn").addEventListener("click", closeEditModal);
    document.getElementById("edit-cancel-btn").addEventListener("click", closeEditModal);
    document.getElementById("edit-modal").addEventListener("click", (event) => {
      if (event.target.id === "edit-modal") closeEditModal();
    });

    document.getElementById("report-type").addEventListener("change", renderReport);
    document.getElementById("report-student-select").addEventListener("change", renderReport);
    document.getElementById("generate-report-btn").addEventListener("click", () => {
      renderReport();
      showToast("Report generated.");
    });
    document.getElementById("print-report-btn").addEventListener("click", () => {
      renderReport();
      window.print();
    });
    document.getElementById("download-report-btn").addEventListener("click", downloadReport);

    refreshAll();
    renderReport();
  }

  document.addEventListener("DOMContentLoaded", init);
})();
