#!/bin/sh
# borrar-repos-ede.sh: deletes the 41 original repositories of EDE whose content is already in the
# repository `ede` (as subtrees), after checking each one. ede-core is NOT in the list (kept on purpose).
#
# usage:
#   sh borrar-repos-ede.sh            dry run: checks each repository and prints what it would delete
#   sh borrar-repos-ede.sh --tags     also creates and pushes the tags <name>/v2.99.0 in ede
#   sh borrar-repos-ede.sh --delete   deletes the repositories that pass the check (irreversible)
#
# Needs curl (and git, for --tags). The GitHub token is read from GH_TOKEN or asked for; it is not
# saved anywhere. A repository is deleted only if its main branch on GitHub is still the commit
# recorded here, and it has no other branch.
set -u
OWNER=jreinaleon
DO_TAGS=0; DO_DELETE=0
for a in "$@"; do
  case "$a" in
    --tags) DO_TAGS=1 ;;
    --delete) DO_DELETE=1 ;;
    *) echo "unknown option: $a"; exit 2 ;;
  esac
done
if [ -z "${GH_TOKEN:-}" ]; then
  printf "GitHub token (input hidden): "; stty -echo 2>/dev/null; read -r GH_TOKEN; stty echo 2>/dev/null; echo
fi
[ -n "$GH_TOKEN" ] || { echo "no token"; exit 1; }
API=https://api.github.com
H1="Authorization: Bearer $GH_TOKEN"
H2="Accept: application/vnd.github+json"

# name  import-commit-in-ede  original-main-sha
DATA="
ede-about c6d0e56ced424d401b49dadade4b8b6399f5ad6d f2ad7f13f08daf1937892fcd9432c959d692319e
ede-calc d28b872f98a7d6c23da349008d01712f4e7bc8a5 cf8c40d5407b3ce3b56feab24e141c06a580aa9a
ede-dialog 19ff529cd4a57cfbcc3b37c1dac50c1c14b5236f 3f66f8e14c6139596d5a32877f494a37caa1ef05
ede-files 68adc3bbc32b9242db45345a4bdc704b61b5e73e 6ee93008cf0c3066a3458fb65132807ca803cb16
ede-help 83870192b3941839706587a73acf9479c3a9e073 528cc5c43cd0c37efb379f1559553a4ec112be12
ede-image-view 7eef4a169effed20db7c57a14dd968aeb3a36f74 a7349e622ced22280a2bd7469ae68d910e19ae41
ede-tip c300107f0f8ab617b65356cc34fb410ae13bd63d 71653082b397220987c1be5c6d4f6e7e918c2911
ede-themes 0a9de4b9b6d3d68a3e3711123b94c4da7a66a9e7 4b89a31713049515e2e6afff2e8d7f7ce6eeb79b
ede-data 7a8d12617d134a9f43813e564731564afc32f1ac 71bcdfa06434c5a91dd7d36a41110de3cfab15b1
ede-fltk e748661533257aea634d6952687989187715fc64 a77cad77def8c5193185cad5095f0e4037576988
ede-compositor 683849ebe9bc8b9fa07253f3b1d8f607b3ce5adc d9f7acbb62a501691a698251c49ecf21c16ff355
ede-games 5ae013236cb9d4b5fc05cf5e580fc1a82ed999a5 b69e36c9a92622081e2ec441fb2a761fcb7d5d8b
ede-applet-battery-monitor e3f3f9e5062c059bcc5e5d416530446101527f31 9f05e17d32e12ec17d4dd5ee4da7086512e3e9ec
ede-applet-clock 68d7765a8b9c6f6edc35ea868199a4a5b881d110 924a058eb3537dc73c5445b36fa4b6738dc4674d
ede-applet-cpu-monitor 2372fb99cfb78525a3a0b1824d030a46597bc8e4 4942cf18e0bb9aabb9fe191575de75eb66912ed6
ede-applet-keyboard-layout 71ae5619863a39ac10dcdd9e3fb47bb7b2bfe659 ab28d7e62661978402e8434cf5e549b2d4e2871e
ede-applet-mem-monitor 87c0785a62f89d356fa7f558164affda056f9c32 8fff891fe8c25f065422a5a9b43940061be27f6a
ede-applet-pager be93869d7cff50a10906737e52d9431993cf0a82 2c140bdf1409d6755bd09ef55b88ba2e505f525c
ede-applet-quick-launch 3ae9de093620773a3fe94ef5bb646a84041481dd 5fcc5b79d0faaad04982061f7308dcb903e37332
ede-applet-start-menu 54148772040a40635337ff169bbe5b6e1c1ee7ba 067fad3759291c9203da46dfd4d70d1f77a38473
ede-applet-system-tray 195964ac2e15b25f0edd0ba9be7975e6d2901197 e224fc966dfb4f1fb8c341f42129143b81762a29
ede-applet-taskbar 02dc2079542a2dbaffa18041ab6fef8f30190676 7fcd95bc0f34f3ed5499b430e319a86d8ad52ecd
ede-applet-volume ed9dff3e8529cdf6b6e91b74b9d378cfa901e0fb 22ef1f68b53f611bd20b71ad58173d4fe01930ff
ede-desktop 01a8c087b89bd791be5d3bc210dc37766a4acb88 2854a8a7803c2cedc98a61044f89b202442ac7c9
ede-panel 672f368528a23e5748fb4ef9c506c84491db0c1d e52255b64f5d60ca51f8f459b863270a90731a71
ede-autostart abcea75b3b91f01d5d44dcb6b5d329e4a1bb243c afdfea5d206ddc037ab80bca8d95220309757b06
ede-bug-tools ce941e71a2a6a7981e309fda8f9c87eaf14550ab 1ea91264a13a63faab6bc799d04717cec4e8c09d
ede-launch e8bf829002c36a434a3cdd0c082937b5d7f5a2d2 71fb86f34b3c12a2ce535bc05be9ed976bb2291d
ede-notify-daemon 12fb9c90618fac3d25565e956a589624bffc50c9 ba818015dd35e8fc71bf43f493dbc12b1e6a4e60
ede-screen-lock eca0570d477eb09dc6ca3b2700d90ead9c9cfd04 633fcc31751ede68585cbdab3cedc16cd22d6777
ede-session fb2ae1018de89f8d6a8be463388a83435d7870b4 c5a03e131bc858213cd6c792ab6727fa1195e184
ede-shutdown 3726520ae3e73b04e7a96cf35e7d481743f57896 7908f16bf4a9f7b82202bda10280df0c4c6238fd
ede-conf 53f044b186281f0fb27cf496583772ea26d48d14 37ae986ac3847c330c3939d35f167c6150f72d12
ede-appearance 1eacedc251caa0b750bbba1a2544f2443752cda9 0b43e1092de1d98524244c6ba824e0ff2acacab9
ede-desktop-conf 4b338b74f3e27e48dfb4acb352e4ffe25d995e8b 78bf8bcdfa4e10f1f6354f2f199d160e68fa6105
ede-input-conf c92c763050d7fc6f59724b39d7554ca1763af9d3 42060e39038853d3cf9b08142c7c2dc7ba79b9f4
ede-keyboard-conf aecd16dd0c287f79e52c9044b4f32359af3d9bdf 360542476df7e9989c4dbb30c7615d98edf6992e
ede-preferred-applications 985b91ae1d92b2977d230dae8d60c559385a9e3f 3e0dc83c98ccd3b3e8e799a6e6b89371b8d33b3e
ede-screensaver-conf 6f239958803be55bc26416c2bbfc8b755f3944c4 847181c3c11d090090c6acc7606d701e65fc1e4c
ede-shortcuts-conf 802a9fd483848e1a9a41305f184bfff6cd7a7dcd 5ffed96088bf662f69e979684c3e2ac883a0e902
ede-timedate 20a138e86f9bd14b387d4c14f127be538b97e423 0cba77a6a6e95fe8e8af6e047afc96061f19a072
"

if [ "$DO_TAGS" = 1 ]; then
  if [ ! -d "$HOME/ede/.git" ]; then
    git clone -q "https://github.com/$OWNER/ede.git" "$HOME/ede" || exit 1
  fi
  echo "$DATA" | while read -r name commit sha; do
    [ -n "$name" ] || continue
    git -C "$HOME/ede" tag -f "$name/v2.99.0" "$commit" >/dev/null
  done
  echo "tags created locally; pushing"
  git -C "$HOME/ede" push -q "https://x-access-token:$GH_TOKEN@github.com/$OWNER/ede.git" $(echo "$DATA" | awk 'NF{print "refs/tags/"$1"/v2.99.0"}') && echo "tags pushed" || echo "tags NOT pushed"
fi

ok=0; skip=0
echo "$DATA" | while read -r name commit sha; do
  [ -n "$name" ] || continue
  now=$(curl -s -H "$H1" -H "$H2" "$API/repos/$OWNER/$name/git/refs/heads/main" | sed -n 's/.*"sha": *"\([0-9a-f]*\)".*/\1/p' | head -1)
  branches=$(curl -s -H "$H1" -H "$H2" "$API/repos/$OWNER/$name/branches" | grep -o '"name": *"[^"]*"' | wc -l)
  if [ "$now" = "$sha" ] && [ "$branches" = 1 ]; then
    if [ "$DO_DELETE" = 1 ]; then
      code=$(curl -s -o /dev/null -w "%{http_code}" -X DELETE -H "$H1" -H "$H2" "$API/repos/$OWNER/$name")
      echo "DELETED $name (HTTP $code)"
    else
      echo "would delete $name (main ok, 1 branch)"
    fi
  else
    echo "SKIP $name: main=${now:-?} expected=$sha branches=$branches"
  fi
done
echo "done. Without --delete nothing was deleted."
