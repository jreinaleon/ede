# Note that this is NOT a relocatable package
# rpm -bb *.spec ; /usr/src/RPM/SPECS
%define ver      	1.0
%define RELEASE		1
%define rel      	%{?CUSTOM_RELEASE} %{!?CUSTOM_RELEASE:%RELEASE}
%define localstatedir   /var/lib

Summary:         The games for the Equinox Desktop Environment.
Name: 		 ede-games
Version: 	 %ver
Release: 	 %rel
Copyright: 	 GPL
Group: 		 System Environment/Base
Source:          ede-games-%{ver}.tar.gz
BuildRoot: 	 /var/tmp/%{name}-%{version}-root
URL: 		 http://sourceforge.net/projects/ede
Prereq: 	 /sbin/install-info
Requires:        efltk >= 2.0.4

%description
Games for the Equinox Desktop Environment.

%prep
%setup -q

%build
./build.gcc --prefix=%{_prefix} 

%install
[ -n "$RPM_BUILD_ROOT" -a "$RPM_BUILD_ROOT" != / ] && rm -rf $RPM_BUILD_ROOT

make prefix=$RPM_BUILD_ROOT%{_prefix} install
 
%clean
[ -n "$RPM_BUILD_ROOT" -a "$RPM_BUILD_ROOT" != / ] && rm -rf $RPM_BUILD_ROOT

%files
%doc AUTHORS COPYING ChangeLog NEWS README
%defattr (-, root, root)
%{_bindir}/*
%{_datadir}/locale/*/*/*
%{_datadir}/ede/*/*/*

%changelog

