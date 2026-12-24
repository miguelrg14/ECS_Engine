// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Platform.hpp"

#include "core/Log.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#pragma comment (lib, "ole32.lib")
#pragma comment (lib, "shell32.lib")

namespace engine::platform
{

    namespace
    {

        /// An argument between quotes, with the rules that Windows uses to take them apart.
        std::wstring quote (const std::wstring & text)
        {
            std::wstring quoted = L"\"";
            std::size_t  slashes = 0;

            for (const wchar_t letter : text)
            {
                if (letter == L'\\') { ++slashes; continue; }

                // Before a quote, each backslash counts double.
                quoted.append (letter == L'"' ? slashes * 2 + 1 : slashes, L'\\');
                quoted += letter;
                slashes = 0;
            }

            quoted.append (slashes * 2, L'\\');
            return quoted + L'"';
        }

        /// Releases a COM object when it goes out of scope.
        template< typename T >
        struct Com
        {
            T * object = nullptr;

            Com () = default;
           ~Com () { if (object) object->Release (); }

            Com (const Com & ) = delete;
            Com & operator = (const Com & ) = delete;

            T *  operator -> () const { return object; }
            T ** address     ()       { return &object; }
        };

        std::wstring read_variable (const wchar_t * name)
        {
            const DWORD room = GetEnvironmentVariableW (name, nullptr, 0);

            if (!room) return {};

            std::wstring value (room, L'\0');

            value.resize (GetEnvironmentVariableW (name, value.data (), room));
            return value;
        }

        /// The window of the system to open files. `how_many` is FOS_ALLOWMULTISELECT or 0.
        std::vector< std::filesystem::path > open_dialog (const std::string & title, const std::string & kind, const std::vector< std::string > & extensions, DWORD how_many)
        {
            // Another part of the program may have started COM already, even in the other mode.
            const HRESULT started = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

            std::vector< std::filesystem::path > files;

            {
                Com< IFileOpenDialog > dialog;
                Com< IShellItemArray > items;

                std::wstring patterns;
                for (const std::string & extension : extensions) patterns += (patterns.empty () ? L"*" : L";*") + from_utf8 (extension).wstring ();

                const std::wstring      name = from_utf8 (kind).wstring ();
                const COMDLG_FILTERSPEC filter { name.c_str (), patterns.c_str () };

                FILEOPENDIALOGOPTIONS options = 0;
                DWORD                 count   = 0;

                if (SUCCEEDED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (dialog.address ())))
                 && SUCCEEDED (dialog->GetOptions   (&options))
                 && SUCCEEDED (dialog->SetOptions   (options | how_many | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR))
                 && SUCCEEDED (dialog->SetTitle     (from_utf8 (title).c_str ()))
                 && SUCCEEDED (dialog->SetFileTypes (1, &filter))
                 && SUCCEEDED (dialog->Show         (GetActiveWindow ()))
                 && SUCCEEDED (dialog->GetResults   (items.address ()))
                 && SUCCEEDED (items->GetCount      (&count)))
                {
                    for (DWORD i = 0; i < count; ++i)
                    {
                        Com< IShellItem > item;
                        PWSTR             path = nullptr;

                        if (SUCCEEDED (items->GetItemAt (i, item.address ())) && SUCCEEDED (item->GetDisplayName (SIGDN_FILESYSPATH, &path)))
                        {
                            files.emplace_back (path);
                            CoTaskMemFree (path);
                        }
                    }
                }
            }

            if (SUCCEEDED (started)) CoUninitialize ();

            return files;
        }
    }

    std::filesystem::path get_user_folder ()
    {
        // Not with getenv: it does not keep the accents of the name of the user.
        if (const std::wstring folder = read_variable (L"GENESIS_USER"); !folder.empty ()) return folder;

        return std::filesystem::path(read_variable (L"APPDATA")) / "Genesis Engine";
    }

    bool recycle (const std::filesystem::path & path)
    {
        // The list of files ends with two zeros.
        std::wstring from = std::filesystem::absolute (path).lexically_normal ().make_preferred ().wstring ();
        from.push_back (L'\0');

        SHFILEOPSTRUCTW operation {};
        operation.wFunc  = FO_DELETE;
        operation.pFrom  = from.c_str ();
        operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | FOF_WANTNUKEWARNING;

        return SHFileOperationW (&operation) == 0 && !operation.fAnyOperationsAborted;
    }

    std::string to_utf8 (const std::filesystem::path & path)
    {
        const std::u8string text = path.generic_u8string ();
        return { reinterpret_cast< const char * >(text.data ()), text.size () };
    }

    std::filesystem::path from_utf8 (const std::string & text)
    {
        return std::u8string(reinterpret_cast< const char8_t * >(text.data ()), text.size ());
    }

    std::filesystem::path get_executable ()
    {
        std::wstring buffer (MAX_PATH, L'\0');

        for (;;)
        {
            const DWORD length = GetModuleFileNameW (nullptr, buffer.data (), DWORD(buffer.size ()));

            if (length < buffer.size ()) { buffer.resize (length); return buffer; }

            buffer.resize (buffer.size () * 2);             // the path did not fit
        }
    }

    bool launch (const std::filesystem::path & executable, const std::vector< std::string > & arguments, const std::filesystem::path & working_folder)
    {
        std::wstring line = make_command_line (executable, arguments);

        STARTUPINFOW        start {};
        PROCESS_INFORMATION process {};

        start.cb = sizeof(start);

        if (!CreateProcessW (executable.c_str (), line.data (), nullptr, nullptr, FALSE, 0, nullptr, working_folder.c_str (), &start, &process)) return false;

        CloseHandle (process.hThread);
        CloseHandle (process.hProcess);
        return true;
    }

    std::wstring make_command_line (const std::filesystem::path & program, const std::vector< std::string > & arguments)
    {
        std::wstring line = quote (program.wstring ());

        for (const std::string & argument : arguments) line += L' ' + quote (from_utf8 (argument).wstring ());

        return line;
    }

    Code_Command find_code_command (const std::string & editor, const std::filesystem::path & file, int line, const std::filesystem::path & project)
    {
        namespace fs = std::filesystem;

        const auto native = [] (const fs::path & path)
        {
            const std::u8string text = fs::path(shell_path (path.empty () ? fs::path(".") : path)).u8string ();

            return std::string(text.begin (), text.end ());
        };

        Code_Command command { from_utf8 (editor), {} };

        if (editor.empty ())
        {
            std::error_code error;

            for (const fs::path & folder : { fs::path(read_variable (L"LOCALAPPDATA")) / "Programs", fs::path(read_variable (L"ProgramFiles")) })
            {
                if (command.program.empty () && fs::exists (folder / "Microsoft VS Code" / "Code.exe", error)) command.program = folder / "Microsoft VS Code" / "Code.exe";
            }

            if (command.program.empty ()) command.program = fs::path(read_variable (L"SystemRoot")) / "System32" / "notepad.exe";
        }

        std::string name = to_utf8 (command.program.stem ());
        for (char & c : name) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');

        // Each program says the line in its own way; with the ones that are not known, only the file.
        if (name == "code" || name == "code - insiders" || name == "codium" || name == "vscodium" || name == "cursor")
        {
            command.arguments.push_back (native (project));

            if (line > 0) command.arguments.insert (command.arguments.end (), { "--goto", native (file) + ':' + std::to_string (line) });
            else          command.arguments.push_back (native (file));
        }
        else
        {
            if (name == "notepad++" && line > 0) command.arguments.push_back ("-n" + std::to_string (line));

            command.arguments.push_back (native (file));
        }

        return command;
    }

    bool open_code (const std::string & editor, const std::filesystem::path & file, int line, const std::filesystem::path & project)
    {
        const Code_Command command = find_code_command (editor, file, line, project);

        std::wstring extension = command.program.extension ().wstring ();
        for (wchar_t & c : extension) if (c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');

        std::error_code error;

        if (extension != L".exe" || !std::filesystem::is_regular_file (command.program, error)) return false;

        return launch (command.program, command.arguments, shell_path (project.empty () ? std::filesystem::path(".") : project));
    }

    std::optional< std::filesystem::path > pick_folder (const std::string & title)
    {
        // Another part of the program may have started COM already, even in the other mode.
        const HRESULT started = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        std::optional< std::filesystem::path > folder;

        {
            Com< IFileOpenDialog > dialog;
            Com< IShellItem      > item;

            FILEOPENDIALOGOPTIONS options = 0;
            PWSTR                 path    = nullptr;

            if (SUCCEEDED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (dialog.address ())))
             && SUCCEEDED (dialog->GetOptions (&options))
             && SUCCEEDED (dialog->SetOptions (options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR))
             && SUCCEEDED (dialog->SetTitle   (from_utf8 (title).c_str ()))
             && SUCCEEDED (dialog->Show       (GetActiveWindow ()))
             && SUCCEEDED (dialog->GetResult  (item.address ()))
             && SUCCEEDED (item->GetDisplayName (SIGDN_FILESYSPATH, &path)))
            {
                folder = path;
                CoTaskMemFree (path);
            }
        }

        if (SUCCEEDED (started)) CoUninitialize ();

        return folder;
    }

    std::vector< std::filesystem::path > pick_files (const std::string & title, const std::string & kind, const std::vector< std::string > & extensions)
    {
        return open_dialog (title, kind, extensions, FOS_ALLOWMULTISELECT);
    }

    std::optional< std::filesystem::path > pick_file_to_open (const std::string & title, const std::string & kind, const std::string & extension)
    {
        const auto files = open_dialog (title, kind, { extension }, 0);

        if (files.empty ()) return std::nullopt;

        return files.front ();
    }

    std::optional< std::filesystem::path > pick_file_to_save (const std::string & title, const std::string & name, const std::string & kind, const std::string & extension)
    {
        // Another part of the program may have started COM already, even in the other mode.
        const HRESULT started = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        std::optional< std::filesystem::path > file;

        {
            Com< IFileSaveDialog > dialog;
            Com< IShellItem      > item;

            const std::wstring      description = from_utf8 (kind).wstring ();
            const std::wstring      pattern     = L"*" + from_utf8 (extension).wstring ();
            const COMDLG_FILTERSPEC filter { description.c_str (), pattern.c_str () };

            FILEOPENDIALOGOPTIONS options = 0;
            PWSTR                 path    = nullptr;

            if (SUCCEEDED (CoCreateInstance (CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (dialog.address ())))
             && SUCCEEDED (dialog->GetOptions          (&options))
             && SUCCEEDED (dialog->SetOptions          (options | FOS_OVERWRITEPROMPT | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR))
             && SUCCEEDED (dialog->SetTitle            (from_utf8 (title).c_str ()))
             && SUCCEEDED (dialog->SetFileTypes        (1, &filter))
             && SUCCEEDED (dialog->SetDefaultExtension (pattern.c_str () + 2))          // without "*."
             && SUCCEEDED (dialog->SetFileName         (from_utf8 (name).c_str ()))
             && SUCCEEDED (dialog->Show                (GetActiveWindow ()))
             && SUCCEEDED (dialog->GetResult           (item.address ()))
             && SUCCEEDED (item->GetDisplayName (SIGDN_FILESYSPATH, &path)))
            {
                file = path;
                CoTaskMemFree (path);
            }
        }

        if (SUCCEEDED (started)) CoUninitialize ();

        return file;
    }

    std::wstring shell_path (const std::filesystem::path & path)
    {
        std::error_code error;

        if (path.empty ()) return {};

        std::filesystem::path full = std::filesystem::absolute (path, error);

        std::wstring text = (error ? path : full).lexically_normal ().make_preferred ().wstring ();

        // "C:\" keeps it: "C:" is the folder where the program is on that drive.
        while (text.size () > 3 && text.back () == L'\\') text.pop_back ();

        return text;
    }

    void show_file (const std::filesystem::path & file)
    {
        const HRESULT started = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        const std::wstring path = shell_path (file);
        PIDLIST_ABSOLUTE   item = nullptr;

        HRESULT result = SHParseDisplayName (path.c_str (), nullptr, &item, 0, nullptr);

        if (SUCCEEDED (result))
        {
            result = SHOpenFolderAndSelectItems (item, 0, nullptr, 0);
            CoTaskMemFree (item);
        }

        if (FAILED (result)) log_warning ("Windows cannot show %s (error 0x%08X)", to_utf8 (file).c_str (), unsigned(result));

        if (SUCCEEDED (started)) CoUninitialize ();
    }

    void show_folder (const std::filesystem::path & folder)
    {
        const HRESULT started = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        // "explore" and not "open": only a folder can be explored, so nothing is ever run.
        const auto result = reinterpret_cast< INT_PTR >(ShellExecuteW (nullptr, L"explore", shell_path (folder).c_str (), nullptr, nullptr, SW_SHOWNORMAL));

        // Up to 32 is not a handle but the reason of the failure.
        if (result <= 32) log_warning ("Windows cannot open the folder %s (error %d)", to_utf8 (folder).c_str (), int(result));

        if (SUCCEEDED (started)) CoUninitialize ();
    }

}
