# Putting Hermes in the stores

What Google Play and the App Store ask for, the answers, and what is left to do. Checked on 29 December 2026. Rules change, so read the linked pages before sending anything in.

Early access through a direct download needs none of the store parts. It does need the privacy policy and the terms, which are up.

## Addresses to give

| Asked for | Answer |
|---|---|
| Privacy policy | https://hermes.caedvx.com/privacy |
| Terms | https://hermes.caedvx.com/terms |
| Account deletion, without the app | https://hermes.caedvx.com/delete-account |
| Support | https://hermes.caedvx.com and the address at the foot of it |
| Source, for the AGPL | https://github.com/caedvx/Hermes |

## In place

| Rule | Where it is met |
|---|---|
| [User content](https://support.google.com/googleplay/android-developer/answer/9876937) and Apple 1.2: terms before posting, report, block, act on reports, contact | Terms on the sign-in page; Report on sessions and comments; removing a friend blocks both ways; `server/reports`; address on the site |
| [AI content](https://support.google.com/googleplay/android-developer/answer/14094294): report from inside the app | "Report answer" under the coach's last answer |
| Apple 5.1.2(i): ask before data goes to a third party's AI | "Let an AI read your gym log?" names OpenAI and what is sent |
| EU AI Act, Article 50: people must know they talk to an AI | Said on that page and under every answer |
| [Deleting an account](https://support.google.com/googleplay/android-developer/answer/13327111) in the app and on the web; Apple 5.1.1(v) | Account page; `/delete-account` |
| Apple privacy manifest | `ios/PrivacyInfo.xcprivacy` |
| Not a medical device | Terms and the foot of the site. Put it in the store description as well |
| Licences of other people's parts | Settings, and `/licences` |

## Google Play forms

**Data safety**

| Data | Collected | Shared | Why | Required |
|---|---|---|---|---|
| Email address | yes | no | Account | Only with an account |
| Name (the chosen one) | yes | no | App function | Only for friends |
| Precise location (routes of shared sessions) | yes | no | App function | Optional |
| Health and fitness: exercise | yes | no | App function | Optional |
| Other user content: notes, comments, questions to the coach | yes | no | App function | Optional |

Encrypted on the way: yes. Can be deleted: yes. OpenAI and Cloudflare work on our behalf, which Google does not count as sharing. Data that never leaves the phone is not "collected".

**Health apps declaration:** activity and fitness. Not a medical device. No Health Connect.

**Location:** used in the foreground service while recording. `ACCESS_BACKGROUND_LOCATION` is not asked for, so its review does not apply. The foreground service type `location` needs a short video showing how a recording is started.

**Exact alarms:** [`USE_EXACT_ALARM`](https://support.google.com/googleplay/android-developer/answer/13161072) is for apps whose core function is an alarm, timer or calendar. The rest timer is an argument, not a certainty. If Google says no, drop it, remove `maxSdkVersion` from `SCHEDULE_EXACT_ALARM`, and ask the person for it before the first rest.

**Target age:** 16 and over. **Ads:** none. **Content rating:** users interact, and share locations with friends.

## App Store forms

**Privacy labels**, all linked to the person, none for tracking: email address, name, precise location, fitness, other user content. **Age rating:** user content, no other flags. **Review notes:** say how to sign in (give a review account with a friend and some sessions), and how to reach the coach.

**Trader status under the DSA:** both stores ask whether you are a trader. A trader's name, address, phone number and mail are shown on the store page in the EU.

## Left to do

1. **Name in the privacy policy.** GDPR Article 13 asks for the identity of whoever is responsible. "CAEDVX" and a mail address are there. If CAEDVX is not a registered name, the person's or company's legal name belongs there too.
2. **Developer accounts.** Google Play costs 25 USD once and Apple 99 USD a year. Both verify who you are, and the holder must be an adult. A new personal Play account has to run a [closed test with 12 testers for 14 days](https://support.google.com/googleplay/android-developer/answer/14151465) before it can publish.
3. **App ID and name.** The app is `com.caedvx.hermes.proof`, called "Hermes Proof". An ID cannot change after publishing. A new ID is a new app, so people move their log over with a backup.
4. **Signing key.** The Android build is signed with a debug key. Make a release key, keep a copy somewhere safe, and note that this too makes phones treat it as another app.
5. **The name Hermes.** Others use it, the fashion house among them. Search the trade mark registers (PRV, EUIPO) for class 9 and 41 before spending money on it. The App Store also refuses a name that is taken.
6. **AGPL and the App Store.** Apple's terms add limits that the AGPL does not allow. Whoever holds the copyright can permit it anyway. That takes a line in the licence, and the consent of everyone who has contributed code. Parts taken from Apollo have the same author.
7. **Muscle figure, CC BY-SA.** The licence forbids technical measures that stop others from using the work. Stores wrap apps in such measures. The same pictures are free in this repository, which is the usual answer, but it is not a settled one.
8. **Qt, LGPL, on iPhone.** Qt is linked statically there. People must be able to link the app with their own Qt. Publishing the complete source with build steps does that.
9. **Apple 1.2 asks for a filter** for objectionable content. There is a report button, blocking and only friends as an audience, but no word filter.
10. **OpenAI and Cloudflare contracts.** Check that a data processing agreement is in place with each. Cloudflare's is part of its terms; OpenAI's is on its [policies page](https://openai.com/policies/data-processing-addendum/).
11. **Charging money.** Selling premium makes this a business: tax registration, the consumer's right to withdraw, and the stores' own payment systems for digital goods.
12. **A lawyer.** The policy and terms describe what the code does and follow the rules above. No lawyer has read them.
