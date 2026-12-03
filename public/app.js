const STORAGE_KEY = "cinerank_wasm_movies_v1";

const SAMPLE_MOVIES = [
  { name: "Inception", genre: "Sci-Fi", ratings: [5, 4.5] },
  { name: "The Dark Knight", genre: "Action", ratings: [5, 5] },
  { name: "Interstellar", genre: "Sci-Fi", ratings: [4.5, 4.5] },
  { name: "Parasite", genre: "Thriller", ratings: [5, 4.5] },
  { name: "Spirited Away", genre: "Animation", ratings: [4.5, 4.5] },
];

const addMovieForm = document.getElementById("add-movie-form");
const movieNameInput = document.getElementById("movie-name");
const movieGenreInput = document.getElementById("movie-genre");
const searchForm = document.getElementById("search-form");
const searchInput = document.getElementById("search-input");
const clearSearchBtn = document.getElementById("clear-search-btn");
const moviesGrid = document.getElementById("movies-grid");
const catalogMeta = document.getElementById("catalog-meta");
const recommendationsList = document.getElementById("recommendations-list");
const recCountPill = document.getElementById("rec-count");
const statusBanner = document.getElementById("status-banner");

const ratingsById = new Map();
let wasmReady = false;
let activeQuery = "";
let statusTimer = null;

let cAddMovie = null;
let cRateMovie = null;
let cGetAllMoviesJson = null;
let cGetRecommendationsJson = null;
let cSearchMoviesJson = null;
let cFreeBuffer = null;

function showStatus(message, type = "success") {
  clearTimeout(statusTimer);
  statusBanner.textContent = message;
  statusBanner.className = `status-banner visible ${type}`;
  statusTimer = setTimeout(() => {
    statusBanner.classList.remove("visible");
  }, 3200);
}

function readJsonAndFree(ptr) {
  if (!ptr) {
    return [];
  }
  try {
    return JSON.parse(Module.UTF8ToString(ptr));
  } finally {
    cFreeBuffer(ptr);
  }
}

function getAllMovies() {
  return readJsonAndFree(cGetAllMoviesJson());
}

function getRecommendations() {
  return readJsonAndFree(cGetRecommendationsJson());
}

function searchMovies(query) {
  return readJsonAndFree(cSearchMoviesJson(query));
}

function saveToStorage() {
  const movies = getAllMovies().map((movie) => ({
    name: movie.name,
    genre: movie.genre,
    ratings: ratingsById.get(movie.id) || [],
  }));
  localStorage.setItem(STORAGE_KEY, JSON.stringify(movies));
}

function populateFromList(entries) {
  for (const entry of entries) {
    if (!entry || !entry.name || !entry.genre) {
      continue;
    }
    const id = cAddMovie(entry.name, entry.genre);
    if (id <= 0) {
      continue;
    }
    const applied = [];
    if (Array.isArray(entry.ratings)) {
      for (const r of entry.ratings) {
        const val = Number(r);
        if (cRateMovie(id, val) === 0) {
          applied.push(val);
        }
      }
    } else if (Number(entry.rating_count) > 0 && Number(entry.average_rating) >= 1) {
      const avg = Number(entry.average_rating);
      const count = Number(entry.rating_count);
      for (let i = 0; i < count; i++) {
        if (cRateMovie(id, avg) === 0) {
          applied.push(avg);
        }
      }
    }
    ratingsById.set(id, applied);
  }
}

function hydrateEngine() {
  let saved = null;
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) {
      const parsed = JSON.parse(raw);
      if (Array.isArray(parsed) && parsed.length > 0) {
        saved = parsed;
      }
    }
  } catch {
    saved = null;
  }

  if (saved) {
    populateFromList(saved);
  } else {
    populateFromList(SAMPLE_MOVIES);
    saveToStorage();
  }
}

function formatVotes(count) {
  return `${count} ${count === 1 ? "rating" : "ratings"}`;
}

function renderRecommendations() {
  const movies = getRecommendations();
  recommendationsList.replaceChildren();
  recCountPill.textContent = String(movies.length);

  if (movies.length === 0) {
    const empty = document.createElement("li");
    empty.className = "muted";
    empty.textContent = "No movies available yet.";
    recommendationsList.appendChild(empty);
    return;
  }

  movies.forEach((movie, index) => {
    const item = document.createElement("li");
    item.className = "rec-card";

    const rank = document.createElement("div");
    rank.className = "rec-rank";
    rank.textContent = `#${index + 1}`;

    const info = document.createElement("div");
    info.className = "rec-info";

    const title = document.createElement("div");
    title.className = "rec-title";
    title.textContent = movie.name;
    title.title = movie.name;

    const genre = document.createElement("div");
    genre.className = "rec-genre";
    genre.textContent = movie.genre;

    info.append(title, genre);

    const score = document.createElement("div");
    score.className = "rec-score";

    const avg = document.createElement("div");
    avg.className = "rec-avg";
    avg.textContent = movie.rating_count ? `${Number(movie.average_rating).toFixed(2)} / 5` : "— / 5";

    const votes = document.createElement("div");
    votes.className = "rec-votes";
    votes.textContent = formatVotes(movie.rating_count);

    score.append(avg, votes);
    item.append(rank, info, score);
    recommendationsList.appendChild(item);
  });
}

function buildStarControls(movie) {
  const group = document.createElement("div");
  group.className = "star-group";
  group.setAttribute("role", "group");
  group.setAttribute("aria-label", `Rate ${movie.name}`);

  const buttons = [];
  const currentRounded = Math.round(Number(movie.average_rating) || 0);

  const setVisualLevel = (level) => {
    buttons.forEach((btn, idx) => {
      btn.classList.toggle("active", idx + 1 <= level);
    });
  };

  for (let star = 1; star <= 5; star++) {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "star-btn";
    btn.textContent = "\u2605";
    btn.setAttribute("aria-label", `Rate ${movie.name} ${star} out of 5`);

    btn.addEventListener("mouseenter", () => setVisualLevel(star));
    btn.addEventListener("focus", () => setVisualLevel(star));
    btn.addEventListener("click", () => {
      if (!wasmReady) {
        return;
      }
      const status = cRateMovie(movie.id, star);
      if (status !== 0) {
        showStatus("Failed to apply rating.", "error");
        return;
      }
      const list = ratingsById.get(movie.id) || [];
      list.push(star);
      ratingsById.set(movie.id, list);
      saveToStorage();
      showStatus(`Rated "${movie.name}" ${star}/5`);
      renderAll();
    });

    buttons.push(btn);
    group.appendChild(btn);
  }

  group.addEventListener("mouseleave", () => setVisualLevel(currentRounded));
  setVisualLevel(currentRounded);
  return group;
}

function renderCatalog() {
  const movies = activeQuery ? searchMovies(activeQuery) : getAllMovies();
  moviesGrid.replaceChildren();

  if (activeQuery) {
    catalogMeta.textContent = `${movies.length} match${movies.length === 1 ? "" : "es"} for "${activeQuery}"`;
  } else {
    catalogMeta.textContent = `${movies.length} movie${movies.length === 1 ? "" : "s"} in catalog`;
  }

  if (movies.length === 0) {
    const empty = document.createElement("div");
    empty.className = "empty-state";
    empty.textContent = activeQuery
      ? `No movies found matching "${activeQuery}".`
      : "No movies added yet. Use the form to add one.";
    moviesGrid.appendChild(empty);
    return;
  }

  movies.forEach((movie) => {
    const card = document.createElement("article");
    card.className = "movie-card";

    const top = document.createElement("div");
    top.className = "movie-top";

    const left = document.createElement("div");
    const title = document.createElement("h3");
    title.className = "movie-title";
    title.textContent = movie.name;

    const genre = document.createElement("span");
    genre.className = "genre-badge";
    genre.textContent = movie.genre;
    left.append(title, genre);

    const summary = document.createElement("div");
    summary.className = "rating-summary";

    const ratingVal = document.createElement("div");
    ratingVal.className = "rating-value";
    ratingVal.textContent = movie.rating_count
      ? `${Number(movie.average_rating).toFixed(2)} / 5`
      : "No ratings";

    const ratingCnt = document.createElement("div");
    ratingCnt.className = "rating-count";
    ratingCnt.textContent = formatVotes(movie.rating_count);

    summary.append(ratingVal, ratingCnt);
    top.append(left, summary);

    const controls = document.createElement("div");
    controls.className = "rate-controls";

    const label = document.createElement("span");
    label.className = "rate-label";
    label.textContent = "Your rating:";

    controls.append(label, buildStarControls(movie));
    card.append(top, controls);
    moviesGrid.appendChild(card);
  });
}

function renderAll() {
  if (!wasmReady) {
    return;
  }
  renderCatalog();
  renderRecommendations();
}

function updateSearchState(query) {
  activeQuery = query.trim();
  clearSearchBtn.hidden = activeQuery.length === 0;
}

addMovieForm.addEventListener("submit", (event) => {
  event.preventDefault();
  if (!wasmReady) {
    showStatus("WebAssembly engine is still loading.", "error");
    return;
  }
  const name = movieNameInput.value.trim();
  const genre = movieGenreInput.value.trim();
  if (!name || !genre) {
    showStatus("Please enter both a movie name and genre.", "error");
    return;
  }

  const newId = cAddMovie(name, genre);
  if (newId <= 0) {
    showStatus("Could not add movie.", "error");
    return;
  }

  ratingsById.set(newId, []);
  saveToStorage();
  addMovieForm.reset();
  showStatus(`Added "${name}" (${genre})`);
  renderAll();
});

searchInput.addEventListener("input", () => {
  updateSearchState(searchInput.value);
  renderCatalog();
});

searchForm.addEventListener("submit", (event) => {
  event.preventDefault();
  updateSearchState(searchInput.value);
  renderCatalog();
});

clearSearchBtn.addEventListener("click", () => {
  searchInput.value = "";
  updateSearchState("");
  renderCatalog();
});

var Module = (window.Module = window.Module || {});
Module.onRuntimeInitialized = () => {
  cAddMovie = Module.cwrap("add_movie", "number", ["string", "string"]);
  cRateMovie = Module.cwrap("rate_movie", "number", ["number", "number"]);
  cGetAllMoviesJson = Module.cwrap("get_all_movies_json", "number", []);
  cGetRecommendationsJson = Module.cwrap("get_recommendations_json", "number", []);
  cSearchMoviesJson = Module.cwrap("search_movies_json", "number", ["string"]);
  cFreeBuffer = Module.cwrap("free_buffer", null, ["number"]);

  hydrateEngine();
  wasmReady = true;
  renderAll();
};
