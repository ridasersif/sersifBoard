# Request an out-of-source build even where RPM macros default to in-source builds.
# This macro is checked for existence, so defining it as 0 still enables it.
%undefine __cmake_in_source_build

# Standard RPM macros with sensible defaults (overridable via rpmbuild --define)
%{!?build_shortcommit: %global build_shortcommit unknown}
%{!?version_string: %global version_string 1.0.0}
%global _gtest 0

Name:           sersif-board
# See https://docs.fedoraproject.org/en-US/packaging-guidelines/Versioning/#_examples
Version:        %{version_string}
Release:        1%{dist}
Summary:        Handwriting note-taking software with PDF annotation support

License:        Proprietary
URL:            https://github.com/ridasersif/sersifBoard
Source0:        %{name}.tar.gz

BuildRequires:  cmake >= 3.10
BuildRequires:  ninja-build
BuildRequires:  desktop-file-utils
BuildRequires:  fdupes
BuildRequires:  gcc-c++
BuildRequires:  gettext
BuildRequires:  git
BuildRequires:  help2man
BuildRequires:  libappstream-glib
%{?_gtest:
BuildRequires:  pkgconfig(gtest)
}
BuildRequires:  pkgconfig(glib-2.0) >= 2.32.0
BuildRequires:  pkgconfig(gtk+-3.0) >= 3.18.9
BuildRequires:  pkgconfig(librsvg-2.0)
BuildRequires:  pkgconfig(libxml-2.0) >= 2.0.0
BuildRequires:  pkgconfig(libqpdf) >= 11.0.0
BuildRequires:  pkgconfig(libzip) >= 1.0.1
BuildRequires:  pkgconfig(lua) >= 5.3
BuildRequires:  pkgconfig(poppler-glib) >= 0.41.0
BuildRequires:  pkgconfig(portaudiocpp) >= 12
BuildRequires:  pkgconfig(sndfile) >= 1.0.25
BuildRequires:  pkgconfig(zlib)
BuildRequires:  pkgconfig(gtksourceview-4) >= 4.0
BuildRequires:  pkgconfig(libcurl)
Recommends:     texlive-scheme-basic
Recommends:     texlive-standalone
Requires:       hicolor-icon-theme
Requires:       %{name}-plugins = %{version}-%{release}
Requires:       %{name}-ui = %{version}-%{release}

%description
Sersif Board is a handwriting note-taking software with PDF annotation support.
Supports Pen input like Wacom Tablets

%package	plugins
Summary:        Default plugin for %{name}
BuildArch:      noarch

%description	plugins
The %{name}-plugins package contains sample plugins for  %{name}.

%package	ui
Summary:        User interface for %{name}
BuildArch:      noarch

%description	ui
The %{name}-ui package contains a graphical user interface for  %{name}.


%prep
%autosetup -n %{name}
# We do not build nor ship the wrapper
sed -i -e 's/SersifBoard-wrapper/SersifBoard/' desktop/ma.sersifacademie.sersifboard.desktop.in

%build
%cmake \
        -DDISTRO_CODENAME="Fedora Linux" \
        -DENABLE_CPPTRACE=OFF \
        %{?_gtest: -DENABLE_GTEST=ON} \
        -DGIT_VERSION=%{build_shortcommit}

%cmake_build

%install
%cmake_install

# We do not use the wrapper
rm -f %{buildroot}%{_bindir}/SersifBoard-wrapper
%find_lang %{name}

# Remove unnecssary scripts
find %{buildroot}%{_datadir}/%{name} -name update-icon-cache.sh -delete -print
%fdupes %{buildroot}%{_datadir}

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/ma.sersifacademie.sersifboard.desktop
appstream-util validate-relax --nonet %{buildroot}%{_metainfodir}/ma.sersifacademie.sersifboard.appdata.xml

%files -f %{name}.lang
%license LICENSE copyright.txt
%doc README.md AUTHORS
%{_bindir}/sersif-board-thumbnailer
%{_bindir}/SersifBoard
%{_datadir}/applications/ma.sersifacademie.sersifboard.desktop
%{_datadir}/icons/hicolor/scalable/apps/ma.sersifacademie.sersifboard.svg
%{_datadir}/icons/hicolor/scalable/mimetypes/*
%{_datadir}/mime/packages/ma.sersifacademie.sersifboard.xml
%{_datadir}/thumbnailers/ma.sersifacademie.sersifboard.thumbnailer
%dir %{_datadir}/%{name}
%{_datadir}/%{name}/palettes/{sersif-board,sersif-classic}.gpl
%{_datadir}/%{name}/resources/{default,legacy}_template.tex
%{_mandir}/man1/*.gz
%{_metainfodir}/ma.sersifacademie.sersifboard.appdata.xml

%files plugins
%{_datadir}/%{name}/plugins

%files ui
%{_datadir}/%{name}/ui

%changelog
* Thu Dec 10 2026 Rida Sersif <support@sersifacademie.ma> - 1.0.0-1
- Release Sersif Board V1.0.0
