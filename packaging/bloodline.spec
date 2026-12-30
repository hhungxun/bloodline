Name:           bloodline
Version:        1.0.0~rc1
Release:        1%{?dist}
Summary:        Obsidian & Crimson hybrid Wayland compositor written in Blood

License:        MIT
URL:            https://github.com/hhungxun/bloodline
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  clang
BuildRequires:  lld
BuildRequires:  wlroots-devel >= 0.20
BuildRequires:  wayland-protocols-devel
BuildRequires:  libxkbcommon-devel
BuildRequires:  pixman-devel
Requires:       wlroots >= 0.20
Requires:       wayland
Requires:       libxkbcommon
Recommends:     xdg-desktop-portal-wlr
Recommends:     xdg-desktop-portal-gtk

%description
bloodline is a hybrid (tiling + floating) Wayland window manager written in the
Blood programming language on top of a thin wlroots-0.20 C FFI bridge. It ships
with four layouts (Dwindle BSP, Master-Stack, Columns, Monocle), Obsidian &
Crimson focus Pulse animations, redacted decision traces, Unix-socket IPC
(blctl), and Blood-native desktop companions.

%prep
%autosetup

%build
make build

%check
make check lint test

%install
make DESTDIR=%{buildroot} PREFIX=/usr install

%files
%license LICENSE
%doc README.md BRAND.md ROADMAP.md CHANGELOG.md
%{_bindir}/bloodline
%{_bindir}/bloodline-session
%{_bindir}/blctl
%{_bindir}/bloodline-launcher
%{_bindir}/bloodline-files
%{_bindir}/bloodline-bar
%{_bindir}/bloodline-welcome
%{_datadir}/wayland-sessions/bloodline.desktop
%{_datadir}/xdg-desktop-portal/bloodline-portals.conf
%{_datadir}/bloodline/bloodline.conf
%{_userunitdir}/bloodline.service
%{_userunitdir}/bloodline-session.target
%{_mandir}/man1/bloodline.1*
%{_mandir}/man1/blctl.1*
