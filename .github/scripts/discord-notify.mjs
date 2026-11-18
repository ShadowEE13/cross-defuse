// Cross Defuse：把 GitHub 事件轉成 Discord 通知
// 由 .github/workflows/discord-notify.yml 呼叫。不需要安裝套件（Node 18 以上內建 fetch）。
//
// 需要的設定（GitHub repo → Settings → Secrets and variables → Actions）：
//   Secret   DISCORD_WEBHOOK_PR       #github-pr 頻道的 Webhook 網址
//   Secret   DISCORD_WEBHOOK_COMMITS  #github-commits 頻道的 Webhook 網址
//   Variable DISCORD_USER_MAP         GitHub 帳號 → Discord 使用者 ID 的 JSON，
//                                     例如 {"ShadowEE13": "123456789012345678"}

import { readFileSync } from 'node:fs';

const env = process.env;
const EVENT_NAME = env.GITHUB_EVENT_NAME;
const EVENT = env.GITHUB_EVENT_PATH ? JSON.parse(readFileSync(env.GITHUB_EVENT_PATH, 'utf8')) : {};
const REPO = env.GITHUB_REPOSITORY;
const SERVER = env.GITHUB_SERVER_URL || 'https://github.com';
const API = env.GITHUB_API_URL || 'https://api.github.com';
const WEBHOOKS = { pr: env.DISCORD_WEBHOOK_PR, commits: env.DISCORD_WEBHOOK_COMMITS };

// ---------- 規則（對應 CONTRIBUTING.md） ----------
const PROTECTED_BRANCHES = ['main', 'dev'];   // 只能透過 PR 合併的分支
const REMIND_AFTER_HOURS = 24;                // review 的回應期限
const COMMIT_FORMAT = /^(feat|fix|docs|refactor|test|chore)(\([a-z0-9-]+\))?: \S/;
const EXEMPT_COMMIT = /^(Merge|Revert) /;     // Git 自動產生的訊息不檢查格式

const COLORS = {
  open: 0x1f6feb, merged: 0x8957e5, approved: 0x2da44e, changes: 0xcf222e,
  comment: 0x6e7781, warn: 0xd29922, info: 0x57606a,
};

// ---------- GitHub 帳號 → Discord 使用者 ----------
const USER_MAP = loadUserMap(env.DISCORD_USER_MAP);

function loadUserMap(raw) {
  if (!raw) return {};
  try {
    const map = {};
    for (const [login, id] of Object.entries(JSON.parse(raw))) {
      if (/^\d+$/.test(String(id))) map[login.toLowerCase()] = String(id);
    }
    return map;
  } catch {
    console.log('DISCORD_USER_MAP 不是合法的 JSON，這次不會 @ 任何人');
    return {};
  }
}

const same = (a, b) => (a || '').toLowerCase() === (b || '').toLowerCase();

function mention(login) {
  const id = USER_MAP[(login || '').toLowerCase()];
  return id ? `<@${id}>` : `**${login}**`;
}

// 除了 login 之外的成員；兩人專案就是「對方」
function othersOf(login) {
  return Object.keys(USER_MAP).filter((l) => !same(l, login));
}

const mentionAll = (logins) => logins.map(mention).join(' ');

// ---------- 文字工具 ----------
function clip(text, max) {
  const s = String(text ?? '');
  return s.length > max ? `${s.slice(0, max - 1)}…` : s;
}

function excerpt(body, max = 300) {
  const s = String(body || '')
    .replace(/<!--[\s\S]*?-->/g, '')   // 去掉 PR 模板裡的註解
    .replace(/\n{3,}/g, '\n\n')
    .trim();
  return clip(s, max);
}

const firstLine = (msg) => String(msg || '').split('\n')[0];
const hoursSince = (iso) => (Date.now() - Date.parse(iso)) / 3_600_000;
const link = (text, url) => `[${text}](<${url}>)`;   // <> 讓 Discord 不額外展開預覽

function makeEmbed({ title, url, description, color }) {
  const embed = { title: clip(title, 256), color };
  if (url) embed.url = url;
  if (description) embed.description = clip(description, 4000);
  return embed;
}

// ---------- 對外連線 ----------
// ping：真正要通知的 GitHub 帳號。訊息裡其他人的名字只顯示、不會讓手機響
// （例如自己開的 PR 不會通知自己）。
async function send(channel, content, embed, ping = []) {
  const url = WEBHOOKS[channel];
  if (!url) {
    const name = channel === 'pr' ? 'DISCORD_WEBHOOK_PR' : 'DISCORD_WEBHOOK_COMMITS';
    console.log(`沒有設定 ${name}，略過這則通知：${firstLine(content)}`);
    return;
  }
  const users = [...new Set(ping.map((login) => USER_MAP[(login || '').toLowerCase()]).filter(Boolean))];
  // parse: [] → 不會觸發 @everyone、@here 或身分組
  const payload = { username: 'GitHub', content: clip(content, 2000), allowed_mentions: { parse: [], users } };
  if (embed) payload.embeds = [embed];

  const res = await fetch(url, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  });
  if (!res.ok) throw new Error(`Discord 回應 ${res.status}：${await res.text()}`);
  console.log(`已送出到 ${channel}：${firstLine(content)}`);
}

async function gh(path) {
  const res = await fetch(`${API}${path}`, {
    headers: {
      Authorization: `Bearer ${env.GITHUB_TOKEN}`,
      Accept: 'application/vnd.github+json',
      'X-GitHub-Api-Version': '2022-11-28',
    },
  });
  if (!res.ok) throw new Error(`GitHub API ${res.status}：${path}`);
  return res.json();
}

// ---------- push：commit 清單、新分支、版本標籤、直接 push 警告 ----------
function isValidCommitMessage(message) {
  const line = firstLine(message);
  return EXEMPT_COMMIT.test(line) || COMMIT_FORMAT.test(line);
}

function commitLine(c) {
  const mark = isValidCommitMessage(c.message) ? '' : '⚠️ ';
  const who = c.author?.username || c.author?.name || '';
  return `${mark}${link(`\`${c.id.slice(0, 7)}\``, c.url)} ${clip(firstLine(c.message), 120)} — ${who}`;
}

function isPrMergeCommit(commit) {
  if (!commit) return false;
  const line = firstLine(commit.message);
  if (/^Merge pull request #\d+/.test(line)) return true;
  // Squash / Rebase merge：由 GitHub 網頁（web-flow）產生、標題結尾是 (#編號)
  return commit.committer?.username === 'web-flow' && /\(#\d+\)$/.test(line);
}

async function onPush() {
  const { ref, sender, commits = [], head_commit: head, compare } = EVENT;
  const actor = sender?.login;
  if (EVENT.deleted) return;

  if (ref.startsWith('refs/tags/')) {
    if (!EVENT.created) return;
    const tag = ref.slice('refs/tags/'.length);
    await send('pr', `🏷️ ${mention(actor)} 推上了版本標籤 **${tag}**`,
      makeEmbed({ title: `${REPO} @ ${tag}`, url: `${SERVER}/${REPO}/tree/${tag}`, color: COLORS.merged }));
    return;
  }

  const branch = ref.replace(/^refs\/heads\//, '');
  const fresh = commits.filter((c) => c.distinct);   // 只列這次新增的 commit

  if (PROTECTED_BRANCHES.includes(branch)) {
    if (isPrMergeCommit(head) || fresh.length === 0) return;   // 經由 PR 合併：#github-pr 已經通知
    await send('pr',
      `⚠️ ${mention(actor)} 直接 push 到 \`${branch}\`，沒有經過 PR。之後請照 CONTRIBUTING 開分支、發 PR。`,
      makeEmbed({
        title: `${branch}：${fresh.length} 個直接 push 的 commit`,
        url: compare,
        description: fresh.map(commitLine).join('\n'),
        color: COLORS.warn,
      }),
      [actor]);
  }

  if (fresh.length === 0) {
    if (EVENT.created) {
      await send('commits', `🌱 ${mention(actor)} 建立了新分支 \`${branch}\``,
        makeEmbed({ title: branch, url: `${SERVER}/${REPO}/tree/${branch}`, color: COLORS.info }));
    }
    return;
  }

  const bad = fresh.filter((c) => !isValidCommitMessage(c.message));
  let content = `${EVENT.created ? '🌱 新分支' : '📦'} \`${branch}\`：${mention(actor)} push 了 ${fresh.length} 個 commit`;
  if (bad.length) {
    content += `\n⚠️ 有 ${bad.length} 個 commit 訊息不符合 \`<類型>(<範圍>): <說明>\` 格式`;
  }
  await send('commits', content, makeEmbed({
    title: `${branch} ← ${fresh.length} 個 commit`,
    url: compare,
    description: fresh.map(commitLine).join('\n'),
    color: bad.length ? COLORS.warn : COLORS.info,
  }), bad.length ? [actor] : []);
}

// ---------- pull_request：開啟、請求 review、合併、關閉 ----------
async function onPullRequest() {
  const { action, pull_request: pr, sender } = EVENT;
  const author = pr.user.login;
  const reviewers = (pr.requested_reviewers || []).map((r) => r.login);
  const title = `#${pr.number} ${pr.title}`;
  const stats = `\`${pr.head.ref}\` → \`${pr.base.ref}\`　${pr.commits} 個 commit · `
    + `${pr.changed_files} 個檔案 · +${pr.additions} −${pr.deletions}`;

  if (['opened', 'reopened', 'ready_for_review'].includes(action)) {
    if (pr.draft) return;
    const targets = reviewers.length ? reviewers : othersOf(author);
    const what = {
      opened: `開了 PR #${pr.number}`,
      reopened: `重新開啟了 PR #${pr.number}`,
      ready_for_review: `把 PR #${pr.number} 從草稿轉為可 review`,
    }[action];
    let content = `📬 ${mention(author)} ${what}`;
    if (targets.length) content += `，${mentionAll(targets)} 請 review`;
    if (!reviewers.length) content += '\n（還沒指定 reviewer，記得在 PR 右側的 Reviewers 選人）';
    // 一般開 PR 時，已指定的 reviewer 會由 review_requested 事件 @，這裡只顯示名字，避免被 @ 兩次。
    // 草稿轉 Ready（草稿期間的 review_requested 被略過）和重新開啟（不會觸發 review_requested）要在這裡 @。
    const ping = action === 'opened' && reviewers.length ? [] : targets;
    if (pr.base.ref === 'main' && pr.head.ref !== 'dev') {
      content += '\n⚠️ 這個 PR 的 base 是 `main`，一般 PR 應該選 `dev`';
    }
    await send('pr', content, makeEmbed({ title, url: pr.html_url, description: stats, color: COLORS.open }), ping);
    return;
  }

  if (action === 'review_requested') {
    if (pr.draft) return;
    // 不論何時指定 reviewer 都要通知（開 PR 後立刻補指定也不能漏）
    const reviewer = EVENT.requested_reviewer?.login;
    if (!reviewer) return;
    await send('pr', `👀 ${mention(reviewer)}，${mention(sender.login)} 請你 review PR #${pr.number}`,
      makeEmbed({ title, url: pr.html_url, description: stats, color: COLORS.open }), [reviewer]);
    return;
  }

  if (action === 'closed') {
    if (pr.merged) {
      const by = pr.merged_by?.login || sender.login;
      let content;
      if (pr.base.ref === 'main') {
        content = `🚀 ${mention(by)} 把 \`${pr.head.ref}\` 合併進 \`main\`（PR #${pr.number}），記得打版本標籤`;
      } else {
        content = `✅ ${mention(by)} 把 PR #${pr.number} 合併進 \`${pr.base.ref}\``;
        if (pr.base.ref === 'dev') content += '\n其他人記得 `git switch dev && git pull`';
      }
      await send('pr', content, makeEmbed({ title, url: pr.html_url, description: stats, color: COLORS.merged }));
    } else {
      await send('pr', `🗑️ ${mention(sender.login)} 關閉了 PR #${pr.number}（沒有合併）`,
        makeEmbed({ title, url: pr.html_url, color: COLORS.info }));
    }
  }
}

// ---------- pull_request_review：Approve／要求修改／留意見 ----------
async function onReview() {
  const { review, pull_request: pr } = EVENT;
  const reviewer = review.user.login;
  const author = pr.user.login;
  const targets = same(reviewer, author) ? othersOf(author) : [author];
  const who = mentionAll(targets);
  const state = String(review.state).toLowerCase();

  let content;
  let color;
  if (state === 'approved') {
    content = `👍 ${mention(reviewer)} Approve 了 PR #${pr.number}${who ? `，${who} 可以合併了` : ''}`;
    color = COLORS.approved;
  } else if (state === 'changes_requested') {
    content = `🔧 ${mention(reviewer)} 要求修改 PR #${pr.number}${who ? `，${who} 請處理後再請對方看一次` : ''}`;
    color = COLORS.changes;
  } else if (state === 'commented') {
    content = `💬 ${mention(reviewer)} 對 PR #${pr.number} 留了 review 意見${who ? ` ${who}` : ''}`;
    color = COLORS.comment;
  } else {
    return;   // dismissed 等狀態不通知
  }
  await send('pr', content, makeEmbed({
    title: `#${pr.number} ${pr.title}`, url: review.html_url, description: excerpt(review.body), color,
  }), targets);
}

// ---------- issue_comment：PR 底下的一般留言 ----------
async function onIssueComment() {
  const { issue, comment } = EVENT;
  if (!issue.pull_request) return;   // 只處理 PR 的留言
  if (comment.user.type === 'Bot') return;
  const actor = comment.user.login;
  const targets = othersOf(actor);
  const who = mentionAll(targets);
  await send('pr', `💬 ${mention(actor)} 在 PR #${issue.number} 留言${who ? ` ${who}` : ''}`,
    makeEmbed({
      title: `#${issue.number} ${issue.title}`, url: comment.html_url, description: excerpt(comment.body), color: COLORS.comment,
    }), targets);
}

// ---------- schedule／手動：每日待處理 PR 提醒 ----------
async function onSchedule() {
  const prs = await gh(`/repos/${REPO}/pulls?state=open&per_page=50`);
  const lines = [];
  const ping = [];

  for (const pr of prs) {
    if (pr.draft) continue;
    const author = pr.user.login;
    const reviews = (await gh(`/repos/${REPO}/pulls/${pr.number}/reviews?per_page=100`))
      .filter((r) => r.user && !same(r.user.login, author) && r.state !== 'PENDING');
    const prLink = link(`#${pr.number} ${clip(pr.title, 60)}`, pr.html_url);

    if (reviews.length === 0) {
      const waited = hoursSince(pr.created_at);
      if (waited < REMIND_AFTER_HOURS) continue;
      const reviewers = (pr.requested_reviewers || []).map((r) => r.login);
      const targets = reviewers.length ? reviewers : othersOf(author);
      lines.push(`⏰ ${prLink}：已等待 review ${Math.floor(waited)} 小時 → ${mentionAll(targets) || '（還沒指定 reviewer）'}`);
      ping.push(...targets);
    } else {
      // 每位 reviewer 的有效狀態 = 他最後一次「不是純留言」的 review。
      // 純留言（COMMENTED）不會蓋掉先前的 Approve 或要求修改；DISMISSED 會讓先前的狀態失效。
      const effective = new Map();
      for (const r of reviews) {
        if (r.state === 'COMMENTED') continue;
        effective.set(r.user.login.toLowerCase(), r);
      }
      const states = [...effective.values()];
      const approvals = states.filter((r) => r.state === 'APPROVED');
      const blocked = states.some((r) => r.state === 'CHANGES_REQUESTED');
      if (approvals.length && !blocked) {
        const since = Math.min(...approvals.map((r) => hoursSince(r.submitted_at)));
        if (since >= REMIND_AFTER_HOURS) {
          lines.push(`✅ ${prLink}：Approve 後已經 ${Math.floor(since)} 小時還沒合併 → ${mention(author)}`);
          ping.push(author);
        }
      }
    }
  }

  if (lines.length === 0) {
    console.log('沒有需要提醒的 PR');
    if (EVENT_NAME === 'workflow_dispatch') {
      await send('pr', '✅ 手動檢查完成：目前沒有超過 24 小時待處理的 PR');
    }
    return;
  }
  await send('pr', `📋 **每日 PR 提醒**\n${lines.join('\n')}`, undefined, ping);
}

// ---------- 進入點 ----------
const HANDLERS = {
  push: onPush,
  pull_request: onPullRequest,
  pull_request_review: onReview,
  issue_comment: onIssueComment,
  schedule: onSchedule,
  workflow_dispatch: onSchedule,
};

const handler = HANDLERS[EVENT_NAME];
if (handler) {
  await handler();
} else {
  console.log(`不處理的事件：${EVENT_NAME}`);
}
