# SPDX-License-Identifier: AGPL-3.0-or-later
# Writes every page in public/ from the text below.
import html
from pathlib import Path

ROOT = Path(__file__).parent
SITE='https://hermes.caedvx.com'
MAIL='caedvx@proton.me'
ASK=f'mailto:{MAIL}?subject=Hermes%20early%20access&amp;body=Hi%2C%20I%20would%20like%20to%20try%20Hermes.%0A%0APhone%3A%20'
def page(path,title,desc,body,script='',ld=''):
    url=SITE+('/' if path=='index' else '/'+path)
    robots='<meta name="robots" content="noindex">\n' if path=='404' else f'<link rel="canonical" href="{url}">\n'
    return f'''<!doctype html>
<html lang="en-GB">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<meta name="description" content="{desc}">
{robots}<meta name="theme-color" content="#0c0d0e">
<meta property="og:title" content="{title}">
<meta property="og:description" content="{desc}">
<meta property="og:type" content="website">
<meta property="og:url" content="{url}">
<meta property="og:image" content="{SITE}/og.png">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="/icon.png" type="image/png">
<link rel="apple-touch-icon" href="/icon.png">
<link rel="preload" href="/fonts/Geist-Variable.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="/style.css">
{ld}</head>
<body>
<a class="skip" href="#main">Skip to the content</a>
<header class="wrap top">
<a class="mark" href="/">HERMES</a>
<nav aria-label="Site"><a href="https://github.com/caedvx/Hermes">Source</a><a href="/privacy"{" aria-current=page" if path=="privacy" else ""}>Privacy</a><a class="stay" href="{ASK if path=='index' else '/'}">{'Ask for early access' if path=='index' else 'About Hermes'}</a></nav>
</header>
<main id="main">
{body}
</main>
<footer><div class="wrap">
<a class="mark" href="https://caedvx.com">CAEDVX</a>
<a href="/privacy">Privacy</a><a href="/terms">Terms</a><a href="/delete-account">Delete your account</a><a href="/licences">Licences</a><a href="https://github.com/caedvx/Hermes">Source code</a><a href="mailto:{MAIL}">{MAIL}</a>
<p>Hermes is in early access. It is not a medical device and gives no medical advice. Maps © <a href="https://www.openstreetmap.org/copyright">OpenStreetMap contributors</a>. Muscle figure changed from Écorché, CC BY-SA 4.0.</p>
</div></footer>
{script}</body>
</html>
'''
def facts(rows): return '<dl class="facts">'+''.join(f'<div><dt>{a}</dt><dd>{b}</dd></div>' for a,b in rows)+'</dl>'
def shot(name,alt,eager=False): return f'<img class="screen" src="/media/{name}.webp" width="780" height="1688" alt="{html.escape(alt)}"{"" if eager else " loading=lazy"}>'
home=f'''<div class="hero"><div class="wrap stage">
<div class="words">
<h1>Your training, on a body you can turn</h1>
<p>Hermes logs your lifting, runs, rides, walks and hikes, and colours in the muscles you worked this week. A few friends can follow along.</p>
<div class="get"><a class="key" href="{ASK}">Ask for early access</a></div>
<p class="state">Early access. Android now, by invitation. iPhone follows once it has been tested on real&nbsp;ones.</p>
</div>
<div class="man" tabindex="0" role="group" aria-label="Drag, or use the arrow keys, to turn the figure"><canvas role="img" aria-label="Muscle figure"></canvas><span class="turn" aria-hidden="true">Drag to turn</span></div>
<div class="week"><ul class="sets" aria-label="Sets for each muscle"></ul><p class="scale" aria-label="The redder, the more sets, up to ten"><span>0</span><i style="background:#4a5156"></i><i style="background:#744043"></i><i style="background:#8c323c"></i><i style="background:#a42334"></i><i style="background:#bc142c"></i><span>10+</span></p></div>
<div class="pick"><p id="pick">Add or remove a workout</p><div class="seg" role="group" aria-labelledby="pick">
<button data-work="push" aria-pressed="true">Push</button><button data-work="pull" aria-pressed="false">Pull</button><button data-work="legs" aria-pressed="true">Legs</button></div></div>
</div></div>

<section class="lift"><div class="wrap">
<div>
<h2>The next number, big enough to read mid-set</h2>
<p>Weight and reps start from last time, which stays marked in red. Drag, finish, and the rest drains down the screen. Try it.</p>
{facts([('Your workouts','Build push, pull, legs or your own from the exercise library. Reorder and swap mid-session.'),
('Half sets','A muscle that only assists gets half a set, which is the count that fits the research on growth best.'),
('Kinds of set','Dumbbells, bodyweight, timed holds, warm-ups and drop sets, in kilos or pounds.'),
('Records','Your best set for every exercise, and what changed since last time.')])}
</div>
<div class="set" role="group" aria-label="A set in Hermes, to try">
<div class="face lifting">
<div class="done" aria-hidden="true"><i></i><i></i><i></i><i></i></div>
<div class="name">Barbell bench press <span id="nth">Set 2 of 4</span></div>
<div class="big"><span id="kg">82.5</span><small>kg</small></div>
<div class="rule" id="kg-rule" role="slider" tabindex="0" aria-label="Weight in kilos" aria-valuemin="2.5" aria-valuemax="300" aria-valuenow="82.5"><canvas></canvas></div>
<div class="big two"><span id="reps">7</span><small>reps</small></div>
<div class="rule" id="reps-rule" role="slider" tabindex="0" aria-label="Reps" aria-valuemin="1" aria-valuemax="30" aria-valuenow="7"><canvas></canvas></div>
<button class="key" id="finish">Finish set 2</button>
</div>
<div class="face rest" hidden>
<div class="water"></div>
<div class="done" aria-hidden="true"><i></i><i></i><i></i><i></i></div>
<div class="big" id="clock" role="timer">2:00</div>
<div class="then" id="then">Then 82.5 kg × 7<span>Last time 80 kg × 6</span></div>
<div class="row"><button class="key dark" id="more">15 s more</button><button class="key" id="skip">Skip rest</button></div>
</div>
</div>
</div></section>

<section class="run"><div class="wrap">
<div class="pair">{shot('run-done','A finished run in Hermes: the route on a street map, 7.21 kilometres in 39:54, and the pace along the way')}{shot('recording','A run being recorded, paused after 0.48 kilometres, with the position on the map')}</div>
<div class="side">
<h2>Runs on real streets, and yours to take with you</h2>
<p>Recording goes on with the screen off. The clock stops at red lights if you want it to.</p>
{facts([('Afterwards','Pace, every kilometre, climb and your fastest 1, 5 and 10&nbsp;km.'),
('Bring them in','GPX and FIT files from other apps and watches.'),
('Take them out','Everything as GPX and JSON, in one file, whenever you like.')])}
</div></div></section>

<section class="friends"><div class="wrap">
<div class="head"><h2>For the few people you actually train with</h2>
<p>Friends join with a code. There is no public profile, no search and no feed of strangers. Nothing is shared until you say so, and the first and last 200&nbsp;metres of a route stay hidden.</p></div>
<div class="fan">
<figure>{shot('board','Seven days compared: training time for four friends')}<figcaption><b>Compare a week</b>By time, distance, weight lifted, sessions, or against your own usual week.</figcaption></figure>
<figure>{shot('feed','The friends feed with runs, rides and gym sessions')}<figcaption><b>See and react</b>Clap, comment, or copy the workout.</figcaption></figure>
<figure>{shot('plans','Planned sessions friends can join, and workouts to copy')}<figcaption><b>Plan the next one</b>Pick a time and see who is coming.</figcaption></figure>
</div>
</div></section>

<section class="duo"><div class="wrap">
<div><h2>Ask what to train, and it has read your log</h2>
<p>An AI coach plans a leg day, swaps an exercise or tells you which muscles are behind. It is told to rest on 22 checked studies, and to say so when they do not settle a question.</p>
<p>It runs on OpenAI, can be wrong, and is no doctor. It reads your gym log only after you allow it. Because each answer costs us money, it is open to a few invited accounts for now.</p></div>
<div><h2>The log works without us</h2>
<p>No account, no ads, no trackers. Gym sessions and routes are kept on your phone, with a backup you hold yourself. An account is only for friends and the coach.</p>
<p>The code is <a href="https://github.com/caedvx/Hermes">open for anyone to read</a>, under the AGPL.</p></div>
</div></section>

<section class="early" id="early-access"><div class="wrap">
<div class="ask"><div><h2>What early access means</h2>
<p>Hermes is a pre-release. We train with it ourselves, and things will still change and break. Keep a backup.</p></div>
<div><p>Write to us with the phone you have. You get the Android app and a way to tell us what went wrong.</p><a class="key" href="{ASK}">Ask for early access</a></div></div>
<div class="cols">
<div><h3>Built and tested</h3><ul><li>The gym log, workouts, rest and the muscle figure</li><li>Recording runs, rides, walks and hikes</li><li>Friends, boards, challenges and plans</li><li>Backup, export and import</li></ul></div>
<div><h3>Still being proven</h3><ul><li>The rest alert with the screen off, which some phones hold back</li><li>Battery use on long recordings</li><li>The iPhone app, which has not been through real training yet</li><li>Friends, with more than a handful of people</li></ul></div>
</div>
</div></section>'''
ld='''<script type="application/ld+json">{"@context":"https://schema.org","@type":"MobileApplication","name":"Hermes","description":"Training log for lifting, running, riding, walking and hiking with friends. In early access.","applicationCategory":"HealthApplication","operatingSystem":"Android","url":"https://hermes.caedvx.com/","license":"https://www.gnu.org/licenses/agpl-3.0.html","author":{"@type":"Organization","name":"CAEDVX","url":"https://caedvx.com"}}</script>
<link rel="modulepreload" href="/figure.js">
<link rel="preload" href="/fig/l00.webp" as="fetch" crossorigin><link rel="preload" href="/fig/p00.webp" as="fetch" crossorigin>
'''
def legal(title,when,short,parts):
    ids=[(h.lower().replace(',','').replace('’','').replace("'",'').replace(' ','-'),h,b) for h,b in parts]
    return f'''<div class="legal"><div class="wrap"><aside aria-label="On this page">{''.join(f'<a href="#{i}">{h}</a>' for i,h,_ in ids)}</aside>
<article><h1>{title}</h1><p class="when">{when}</p>{short}
{''.join(f'<h2 id="{i}">{h}</h2>{b}' for i,h,b in ids)}</article></div></div>'''
def table(head,rows): return '<div class="scroll"><table><thead><tr>'+''.join(f'<th>{h}</th>' for h in head)+'</tr></thead><tbody>'+''.join('<tr>'+''.join(f'<td>{c}</td>' for c in r)+'</tr>' for r in rows)+'</tbody></table></div>'
M=f'<a href="mailto:{MAIL}">{MAIL}</a>'
privacy=legal('Privacy policy','In force from 29 December 2026. For the Hermes app, its server and this website.',
'''<div class="short"><h3>In short</h3><ul>
<li>You can use the log without an account. It then stays on your phone.</li>
<li>With an account, we keep your mail address, the name you choose, and what you choose to share with friends.</li>
<li>The AI coach is off until you allow it. Then OpenAI gets your gym log, never your name, address, runs or location.</li>
<li>No ads, no analytics, no trackers, and nothing is sold.</li>
<li>Deleting your account in the app deletes it from our server at once.</li></ul></div>''',[
('Who is responsible',f'<p>Hermes is made and run by CAEDVX, an independent developer. CAEDVX decides why and how the data described here is used (the “controller” in the law). Write to {M} about anything on this page.</p>'),
('What stays on your phone','<p>These are kept in the app’s own storage on your phone and we cannot see them:</p><ul><li>your workouts, exercises, sets, weights, reps and rests</li><li>recordings of runs, rides, walks and hikes, with the position, height, speed and time of each point</li><li>titles, notes and settings</li></ul><p>The app also writes a backup on the phone: in Download/Hermes on Android, and in the app’s folder in Files on iPhone. Your phone’s own cloud backup may copy app data, depending on your settings with Apple or Google.</p><p>Exports and backups show where you have been, and so probably where you live. Think before you pass one on.</p>'),
('What the phone is asked for',table(['Access','What for','When'],[
['Location','To draw your route and measure distance, pace and climb','While you record, also with the screen off. Recording always shows a notification on Android and the location mark on iPhone. Never otherwise'],
['Notifications','Rest alerts, planned sessions and the recording in progress','After you allow them'],
['Alarms and vibration','To alert you on time when a rest is over, also when the phone sleeps','During a rest or before a planned session'],
['Internet','Maps, friends and the AI coach','When you use them']])+'<p>You can refuse each of them in the phone’s settings. The rest of the app goes on working.</p>'),
('What we keep with an account',table(['What','Why','How long'],[
['Mail address','To sign you in and to know which account is yours','Until you delete the account'],
['Sign-in codes, scrambled so that we cannot read them, and how many were sent','To check the code, and to stop people from sending codes to others','The code for 10 minutes, the counts for up to 2 days'],
['Signed-in phones, as a scrambled key','To keep you signed in','A year from last use, or until you sign out'],
['The name you choose, your friend code and your friends','So that friends know who you are','Until you change or delete them'],
['Sessions you share: sport, start, duration, distance, climb, splits, route, exercises, sets, weights, muscles, title and note','To show them to your friends and count them on boards','Until you stop sharing them or delete the account. The latest 1,000 are kept'],
['Claps and comments','To show them to friends of the session’s owner','Until removed, or the session or account is'],
['Challenges and plans','To train together','Challenges for 7 days after their end. Plans with a time for 6 hours after it. Plans without one until deleted'],
['Whether the account may use the AI coach, and what its answers cost each month','To keep within our budget','Until you delete the account; costs for about two months'],
['Reports: what was reported, by whom and about whom','To keep people safe from abuse','180 days at most'],
['Mail addresses barred for abuse, scrambled','So that they cannot sign up again','While the bar stands']])+'<p>The parts of a route near its start and end are cut away before it leaves your phone: 200 metres unless you choose otherwise.</p>'),
('Who sees what you share','<p>Only friends you have added with a code. They see your name, the sessions you share, your place on boards, your claps and comments, and the plans and challenges you join. A comment shows only to people who are friends with both you and the session’s owner.</p><p>Sharing is off until you turn it on, for one session or for every session. You can stop sharing a session at any time. When you remove a friend, both of you lose sight of each other’s training and your old code stops working.</p>'),
('The AI coach','<p>The coach is open to invited accounts, and off until you allow it in the app. When you ask it something, our server sends OpenAI your question and the conversation so far, your workouts, your gym days from the last weeks and how many sets each muscle got.</p><p>We never send your name, mail address, friends, recordings or location. Do not write anything in a question that you would not want OpenAI to have.</p><p>We ask OpenAI not to store the answers, and data sent this way is not used to train its models. OpenAI may keep it for up to 30 days to look for abuse. We do not keep questions or answers ourselves, unless you report one.</p><p>You can take the permission back in the app’s settings. The coach makes no decision about you with legal or similar effect.</p>'),
('Maps','<p>Map pictures come from OpenFreeMap, run by Hyperknot Software Kft. in Hungary. To send a map, it gets your IP address and which area is shown, but not your route or who you are. It says its access logs hold no IP addresses, and that error logs, which can, are kept for 7 days. See <a href="https://openfreemap.org/privacy/">its privacy policy</a>.</p>'),
('This website','<p>This site sets no cookies and has no analytics. Cloudflare delivers it, and handles your IP address to do so and to keep attacks away.</p>'),
('Who works for us',table(['Company','What it does','Where'],[
['Cloudflare','Runs our server and database, delivers this site and sends sign-in codes','The database is in Western Europe. Cloudflare, Inc. is American and works worldwide'],
['OpenAI','Writes the AI coach’s answers, if you allow it','Mainly the United States'],
['Proton','Carries the mail you write to us','Switzerland']])+'<p>Where data can leave the EU and EEA, it does so under the European Commission’s adequacy decisions, such as the one for the EU-US Data Privacy Framework, or its standard contractual clauses. Write to us for a copy.</p><p>We give data to authorities only when the law makes us.</p>'),
('Why the law lets us','<ul><li><b>To give you the service you asked for</b> (GDPR Article 6(1)(b)): your account, signing in, friends and sharing.</li><li><b>Your consent</b> (Articles 6(1)(a) and 9(2)(a)): training can say something about your health, so we treat what you share and what the AI coach reads as health data. Sharing and the coach start only when you turn them on, and stop when you turn them off.</li><li><b>Our legitimate interest</b> (Article 6(1)(f)) in keeping the service safe: limits on sign-in codes and requests, reports and bars.</li><li><b>The law</b> (Article 6(1)(c)), when it requires us to keep or hand over something.</li></ul>'),
('Your rights',f'<p>You can ask to see your data, get a copy of it to take elsewhere, have it corrected or deleted, limit how we use it, object to it, and take back consent. What was done before you took it back stays lawful. The app does most of this directly: “Export everything”, editing, “Stop sharing” and “Delete account”. For the rest, write to {M} from the address of your account. We answer within a month, and it costs nothing.</p><p>If you think we are doing something wrong, you can complain to the data protection authority where you live. In Sweden that is <a href="https://www.imy.se/en/">Integritetsskyddsmyndigheten</a>.</p>'),
('Deleting','<p>In the app, open Settings, then your account, then “Delete account”. Everything we keep about you goes from our server at once: address, name, friends, sessions, comments, claps, plans and challenges. Backups that Cloudflare makes of the database are overwritten within 30 days. Reports others made can stay for the rest of their 180 days. You can also <a href="/delete-account">ask by mail</a>.</p><p>The log on your phone is yours and is not touched. Delete the app to remove it, and its folder in Download on Android.</p>'),
('Safety','<p>Traffic is encrypted. Sign-in codes and keys are kept only as scrambled values, so a stolen copy of the database would not let anyone sign in. Our server logs errors, without addresses, questions or answers. If something leaks that puts you at risk, we tell you and the authority as the law requires.</p>'),
('Age','<p>You must be 16 or older to have an account. If you know of someone younger who has one, write to us and we delete it.</p>'),
('Changes','<p>If this policy changes in a way that matters, the app or a mail tells you before it takes effect. Every older version is in the <a href="https://github.com/caedvx/Hermes/commits/cpp/site/public/privacy.html">history of this page</a>.</p>')])
terms=legal('Terms of use','In force from 29 December 2026. By making an account you agree to them.',
'''<div class="short"><h3>In short</h3><ul><li>Hermes is a pre-release. It can fail, so keep backups.</li><li>It is not medical advice. You decide what your body can take.</li><li>Be decent to your friends. Abuse gets removed.</li><li>You can leave at any time, and take your data with you.</li></ul></div>''',[
('Who and what',f'<p>These terms are between you and CAEDVX, who makes Hermes. They cover the app and the server behind it. Reach us at {M}.</p><p>The gym log and recordings need no account. Friends and the AI coach do.</p>'),
('Early access','<p>Hermes is offered before it is finished, at no charge, so that we can find out what does not work. Features can change or go away, and the server can be down. We try to give notice before anything you rely on goes away. Save a backup before you update, and do not let Hermes hold the only copy of something you cannot lose.</p>'),
('Your account','<p>You must be 16 or older. Use your own mail address and keep your inbox safe, because whoever can read your sign-in code can sign in as you. Tell us if someone has.</p>'),
('Your health','<p>Hermes is a log. It is not a medical device, and it does not diagnose, treat, cure or prevent anything. Numbers such as pace, climb, estimated bests and sets per muscle are estimates and can be wrong.</p><p>Training can hurt you. Talk to a doctor before you start if you are ill, injured, pregnant or unsure. Stop if you feel pain, dizzy or short of breath. In an emergency, call the emergency number, 112 in the EU.</p><p>Look up from the phone when you are in traffic or under a bar.</p>'),
('The AI coach','<p>Answers are written by an AI and can be wrong, also when they sound certain. Check a suggested weight or exercise against your own sense before you do it. Do not use it for questions about illness, injury, medicine, eating disorders or anything urgent. You can report a bad answer below it.</p><p>The coach is open by invitation, with a monthly limit, and we can close it.</p>'),
('What you share','<p>What you write and record stays yours. By sharing it, you let us store it and show it to your friends, for as long as you share it and for that purpose only.</p><p>Friends can take a copy of a workout you share. Stopping does not take back copies they made.</p>'),
('What is not allowed','<ul><li>threats, harassment, hate, or urging anyone to hurt themselves</li><li>sexual content, and anything at all that sexualises children</li><li>sharing someone’s private information, such as where they live, without their consent</li><li>posing as someone else, spam and advertising</li><li>anything illegal, or that infringes someone’s rights</li><li>breaking into, overloading or misusing the server or the AI coach</li></ul><p>There is no tolerance for abusive content or abusive users.</p>'),
('Reporting and removing',f'<p>Every session and comment from someone else has a “Report” button, and removing a friend blocks them from you. Anyone, also without an account, can report something illegal to {M}: say what it is, where it is and why.</p><p>A person reads every report, and we aim to do so within 24 hours. We can remove what breaks these terms, and close and bar accounts that do so badly or repeatedly. We tell the person concerned what we did and why, unless the law forbids it. Whoever disagrees can answer that mail, and we look at it again.</p>'),
('Ending it','<p>Delete your account in the app whenever you like. We can end an account that breaks these terms, or close the service. If we close it, we say so at least 30 days ahead when we can, so that you can save what you want. The log on your phone goes on working without us.</p>'),
('The code','<p>Hermes is free software under the <a href="https://www.gnu.org/licenses/agpl-3.0.html">GNU Affero General Public License</a>, version 3 or later. That licence, and not these terms, decides what you may do with the code. Other people’s parts are listed under <a href="/licences">Licences</a>.</p>'),
('What we answer for','<p>Hermes is given as it is, without promises that it is always right, available or fit for a certain purpose. As far as the law allows, we do not answer for lost data, injuries or other loss from using it.</p><p>Nothing here limits what we answer for when we cause harm on purpose or through gross negligence, when someone is killed or injured by our negligence, or any right the law gives you as a consumer and that cannot be signed away.</p>'),
('Apple and Google','<p>If you got Hermes from an app store, the store’s own terms apply too. These terms are with CAEDVX alone, not with Apple or Google. They have no duty to maintain or support Hermes or to handle claims about it. Apple and its subsidiaries may enforce these terms against you as a third party. You confirm that you are not in a country under a US embargo or on a US list of prohibited parties.</p>'),
('Law and changes','<p>Swedish law applies. If you are a consumer, you keep the protection of the law where you live, and can go to court there.</p><p>If we change these terms in a way that matters, the app or a mail tells you at least 14 days before. If you do not agree, delete your account before then.</p>')])
delete=legal('Delete your Hermes account','For the Hermes app by CAEDVX, on Android and iPhone.','',[
('In the app','<ol style="padding-left:20px"><li>Open Hermes and go to Settings.</li><li>Open your account.</li><li>Press “Delete account” and confirm.</li></ol><p>It happens at once and cannot be undone.</p>'),
('Without the app',f'<p>Write to {M} from the mail address of the account, with the subject “Delete my account”. We delete it within 7 days and tell you when it is done. If you write from another address, we first ask you to confirm from the right one.</p><p><a class="key" style="margin-top:10px" href="mailto:{MAIL}?subject=Delete%20my%20account&amp;body=Please%20delete%20the%20Hermes%20account%20with%20this%20mail%20address.">Write the mail</a></p>'),
('What is deleted','<ul><li>your mail address, name, friend code and list of friends</li><li>every session you shared, with its route, claps and comments</li><li>claps and comments you gave others</li><li>your plans and challenges</li><li>access to the AI coach, and what it cost</li></ul>'),
('What can remain','<ul><li>Copies of the database that Cloudflare keeps against accidents, for up to 30 days.</li><li>Reports someone made about you, for up to 180 days from the report.</li><li>If the account was barred for abuse, a scrambled value of the address.</li><li>The log on your own phone. It was never ours. Delete the app, and the folder Download/Hermes on Android, to remove it.</li></ul>'),
('Only some of it',f'<p>You do not have to delete the account to remove something. Open a shared session and press “Stop sharing”, or delete a comment, plan or challenge. For anything else, write to {M}.</p>')])
def ext(u,t): return f'<a href="{u}">{t}</a>'
lic=legal('Licences','Hermes is free software, and stands on other people’s work.','',[
('Hermes',f'<p>Copyright © 2026 CAEDVX. Free software under the {ext("https://www.gnu.org/licenses/agpl-3.0.html","GNU Affero General Public License")}, version 3 or, at your choice, any later one. It comes without any warranty. The complete source of the app, server and this site is at {ext("https://github.com/caedvx/Hermes","github.com/caedvx/Hermes")}.</p>'),
('Parts in the app',table(['Part','Licence'],[
[ext('https://www.qt.io','Qt 6')+', © The Qt Company Ltd. and other contributors',ext('https://www.gnu.org/licenses/lgpl-3.0.html','LGPL 3.0')+'. Source at '+ext('https://download.qt.io/official_releases/qt/','download.qt.io')+'. You can build Hermes with your own changed Qt from our source'],
[ext('https://github.com/maplibre/maplibre-native','MapLibre Native')+' and MapLibre Native Qt, © MapLibre contributors and Mapbox',ext('https://opensource.org/license/bsd-2-clause','BSD 2-Clause')+'. '+ext('/maplibre-licences.txt','Full text, with the parts inside it')],
[ext('https://openssl-library.org','OpenSSL 3')+', © The OpenSSL Project Authors (Android)',ext('https://www.apache.org/licenses/LICENSE-2.0','Apache 2.0')],
[ext('https://sqlite.org','SQLite'),'Public domain'],
[ext('https://github.com/vercel/geist-font','Geist')+', © The Geist Project Authors',ext('/fonts/Geist-LICENSE.txt','SIL Open Font License 1.1')]])),
('Muscle figure',f'<p>Changed from {ext("https://github.com/Charleeh/ecorche","Écorché")}, {ext("https://creativecommons.org/licenses/by-sa/4.0/","CC BY-SA 4.0")}. It is based on {ext("https://dbarchive.biosciencedbc.jp/en/bodyparts3d/","BodyParts3D")}, © The Database Center for Life Science, CC BY 4.0, and {ext("https://www.z-anatomy.com/","Z-Anatomy")} by Gauthier Kervyn, CC BY-SA 4.0. The parts were joined, smoothed, reshaped and rendered for Hermes. Our pictures of it, in the app and on this site, are under CC BY-SA 4.0 too.</p>'),
('Maps',f'<p>Map tiles from {ext("https://openfreemap.org","OpenFreeMap")}, © {ext("https://openmaptiles.org","OpenMapTiles")}, with data © {ext("https://www.openstreetmap.org/copyright","OpenStreetMap contributors")} under the Open Database License.</p>'),
('Names','<p>Apple, iPhone, Android, Google, OpenAI and other names belong to their owners. They are used to say what works with what, and none of them stands behind Hermes.</p>')])
gone=f'<div class="legal"><div class="wrap" style="display:block;min-height:46vh"><h1>Nothing here</h1><p>The page has moved or never was. <a href="/">Back to Hermes</a></p></div></div>'
out={
'index':page('index','Hermes: a training log for lifting, running and friends','Log your lifting, runs, rides, walks and hikes, see the muscles you worked on a body you can turn, and train with a few friends. In early access.',home,'<script type="module" src="/page.js"></script>\n',ld),
'privacy':page('privacy','Privacy policy · Hermes','What Hermes keeps, where, for how long and who sees it.',privacy),
'terms':page('terms','Terms of use · Hermes','The terms for using Hermes in early access.',terms),
'delete-account':page('delete-account','Delete your account · Hermes','How to delete your Hermes account and data, in the app or by mail.',delete),
'licences':page('licences','Licences · Hermes','The licences of Hermes and of the work it is built on.',lic),
'404':page('404','Not found · Hermes','This page does not exist.',gone)}
for k,v in out.items(): open(ROOT / f'public/{k}.html','w').write(v)
open(ROOT / 'public/robots.txt','w').write(f'User-agent: *\nAllow: /\n\nSitemap: {SITE}/sitemap.xml\n')
open(ROOT / 'public/sitemap.xml','w').write('<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'+''.join(f'<url><loc>{SITE}/{p}</loc><lastmod>2026-12-29</lastmod></url>\n' for p in ['','privacy','terms','delete-account','licences'])+'</urlset>\n')
open(ROOT / 'public/_headers','w').write("""/*
  X-Content-Type-Options: nosniff
  Referrer-Policy: no-referrer
  Strict-Transport-Security: max-age=31536000
  Content-Security-Policy: default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; frame-ancestors 'none'; base-uri 'none'; form-action 'none'
/fig/*
  Cache-Control: public, max-age=604800
/fonts/*
  Cache-Control: public, max-age=31536000, immutable
""")
