#pragma once

#include <exception>
#include <functional>
#include <iostream>

namespace Nui::Detail
{
    /**
     * @brief Calls a window's close handler. It runs inside native callbacks that exceptions must not cross, so a
     * throwing handler ends the process.
     */
    inline bool callCloseHandler(std::function<bool()> const& handler)
    {
        try
        {
            return handler();
        }
        catch (std::exception const& exception)
        {
            std::cerr << "Nui: the close handler threw, terminating: " << exception.what() << std::endl;
        }
        catch (...)
        {
            std::cerr << "Nui: the close handler threw, terminating" << std::endl;
        }
        std::terminate();
    }
}
